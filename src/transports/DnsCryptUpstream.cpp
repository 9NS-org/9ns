#include "transports/DnsCryptUpstream.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

#include <sodium.h>

#include "core/net/Net.h"
#include "core/net/ProxyTunnel.h"

#include "transports/DnsCryptWire.h"

using namespace dnscrypt_detail;


DnsCryptUpstream::DnsCryptUpstream(std::string name, const DnsStamp& stamp)
    : Upstream(std::move(name), "dnscrypt"), stamp_(stamp) {
    if (stamp_.address.empty()) {
        throw std::runtime_error("upstream '" + this->name() + "': DNSCrypt stamps without an address are not supported");
    }
    if (stamp_.providerName.empty()) {
        throw std::runtime_error("upstream '" + this->name() + "': DNSCrypt stamp has no provider name");
    }
    buildTxtQuery(stamp_.providerName, 0);  // throws if the provider name is not a valid DNS name
    parseEndpoint(stamp_.address, kDefaultPort, server_, serverLength_);
}

bool DnsCryptUpstream::exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) {
    if (query.size() < dns::kHeaderSize) {
        error = "query is too short";
        return false;
    }
    if (sodium_init() < 0) {
        error = "libsodium failed to initialize";
        return false;
    }
    const uint16_t id = readU16(query, 0);

    std::array<uint8_t, 32> resolverPk{};
    std::array<uint8_t, 8> clientMagic{};
    uint16_t esVersion = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!haveCertificate_ || unixNow() > certificateEnd_) {
            haveCertificate_ = false;
            if (!fetchCertificate(error)) {
                return false;
            }
        }
        resolverPk = resolverPk_;
        clientMagic = clientMagic_;
        esVersion = esVersion_;
    }

    std::array<uint8_t, crypto_box_PUBLICKEYBYTES> clientPk{};
    std::array<uint8_t, crypto_box_SECRETKEYBYTES> clientSk{};
    crypto_box_keypair(clientPk.data(), clientSk.data());

    std::array<uint8_t, 12> clientNonce{};
    randombytes_buf(clientNonce.data(), clientNonce.size());
    std::array<uint8_t, crypto_box_NONCEBYTES> nonce{};  // the 12 client bytes followed by zeros
    std::copy(clientNonce.begin(), clientNonce.end(), nonce.begin());

    std::array<uint8_t, crypto_box_BEFORENMBYTES> key{};
    dns::Bytes padded = query;
    padQuery(padded);
    dns::Bytes cipher(padded.size() + crypto_box_MACBYTES);
    int rc = 0;
    if (esVersion == 2) {
        rc = crypto_box_curve25519xchacha20poly1305_beforenm(key.data(), resolverPk.data(), clientSk.data());
        if (rc == 0) {
            rc = crypto_box_curve25519xchacha20poly1305_easy_afternm(cipher.data(), padded.data(), padded.size(),
                                                                     nonce.data(), key.data());
        }
    } else {
        rc = crypto_box_beforenm(key.data(), resolverPk.data(), clientSk.data());
        if (rc == 0) {
            rc = crypto_box_easy_afternm(cipher.data(), padded.data(), padded.size(), nonce.data(), key.data());
        }
    }
    if (rc != 0) {
        error = "cannot encrypt the DNSCrypt query";
        return false;
    }

    dns::Bytes packet;
    packet.reserve(clientMagic.size() + clientPk.size() + clientNonce.size() + cipher.size());
    packet.insert(packet.end(), clientMagic.begin(), clientMagic.end());
    packet.insert(packet.end(), clientPk.begin(), clientPk.end());
    packet.insert(packet.end(), clientNonce.begin(), clientNonce.end());
    packet.insert(packet.end(), cipher.begin(), cipher.end());

    const auto looksLikeReply = [&clientNonce](const dns::Bytes& p) {
        return p.size() >= kReplyHeaderBytes + crypto_box_MACBYTES &&
               std::equal(kResolverMagic.begin(), kResolverMagic.end(), p.begin()) &&
               std::equal(clientNonce.begin(), clientNonce.end(), p.begin() + 8);
    };

    // Opens a reply and checks its padding. Only the reply nonce and ciphertext are used.
    const auto openReply = [&](const dns::Bytes& reply, dns::Bytes& plain, std::string& why) -> bool {
        if (!looksLikeReply(reply)) {
            why = "DNSCrypt reply does not match the query";
            return false;
        }
        std::array<uint8_t, crypto_box_NONCEBYTES> replyNonce{};
        std::copy(reply.begin() + 8, reply.begin() + static_cast<std::ptrdiff_t>(kReplyHeaderBytes),
                  replyNonce.begin());
        const size_t cipherLength = reply.size() - kReplyHeaderBytes;
        dns::Bytes opened(cipherLength - crypto_box_MACBYTES);
        const unsigned char* ciphertext = reply.data() + kReplyHeaderBytes;
        int status = 0;
        if (esVersion == 2) {
            status = crypto_box_curve25519xchacha20poly1305_open_easy_afternm(
                opened.data(), ciphertext, cipherLength, replyNonce.data(), key.data());
        } else {
            status = crypto_box_open_easy_afternm(opened.data(), ciphertext, cipherLength, replyNonce.data(),
                                                  key.data());
        }
        if (status != 0) {
            why = "cannot decrypt the DNSCrypt reply";
            return false;
        }
        if (!unpad(opened)) {
            why = "DNSCrypt reply has bad padding";
            return false;
        }
        plain = std::move(opened);
        return true;
    };

    dns::Bytes reply;
    dns::Bytes plain;
    bool overTcp = false;
    if (!roundTripUdp(packet, looksLikeReply, reply, error)) {
        overTcp = true;
        if (!roundTripTcp(packet, reply, error)) {
            return false;
        }
    }
    if (!openReply(reply, plain, error)) {
        return false;
    }
    // A truncated UDP answer is asked again over TCP, as with plain DNS.
    if (!overTcp && plain.size() >= dns::kHeaderSize && (plain[2] & 0x02) != 0) {
        if (!roundTripTcp(packet, reply, error) || !openReply(reply, plain, error)) {
            return false;
        }
    }

    if (plain.size() < dns::kHeaderSize || !dns::isResponseFor(plain, id)) {
        error = "DNSCrypt reply does not match the query id";
        return false;
    }
    response = std::move(plain);
    return true;
}

bool DnsCryptUpstream::roundTripUdp(const dns::Bytes& packet, const ReplyFilter& accept, dns::Bytes& reply,
                                    std::string& error) const {
    Socket udp = openConnected(server_, serverLength_, SOCK_DGRAM, IPPROTO_UDP, error);
    if (!udp.valid()) {
        return false;
    }
    const int size = static_cast<int>(packet.size());
    if (::send(udp.get(), reinterpret_cast<const char*>(packet.data()), size, 0) != size) {
        error = "cannot send to DNSCrypt server (error " + std::to_string(WSAGetLastError()) + ")";
        return false;
    }

    // Packets that fail the filter are dropped, and reading continues until the deadline.
    const NetClock::time_point deadline = NetClock::now() + kNetTimeout;
    std::vector<char> buffer(kMaxUdpReply);
    for (;;) {
        if (NetClock::now() >= deadline) {
            error = "no valid reply from DNSCrypt server before the timeout";
            return false;
        }
        setReceiveDeadline(udp.get(), deadline);
        const int received = ::recv(udp.get(), buffer.data(), static_cast<int>(buffer.size()), 0);
        if (received <= 0) {
            error = "no reply from DNSCrypt server (error " + std::to_string(WSAGetLastError()) + ")";
            return false;
        }
        reply.assign(buffer.begin(), buffer.begin() + received);
        if (accept(reply)) {
            return true;
        }
    }
}

std::string DnsCryptUpstream::numericServerHost() const {
    char host[NI_MAXHOST] = {};
    return getnameinfo(reinterpret_cast<const sockaddr*>(&server_), serverLength_, host, sizeof(host), nullptr, 0,
                       NI_NUMERICHOST) == 0
               ? std::string(host)
               : std::string();
}

uint16_t DnsCryptUpstream::numericServerPort() const {
    char service[16] = {};
    if (getnameinfo(reinterpret_cast<const sockaddr*>(&server_), serverLength_, nullptr, 0, service,
                    sizeof(service), NI_NUMERICSERV) != 0)
        return kDefaultPort;
    return static_cast<uint16_t>(std::atoi(service));
}

bool DnsCryptUpstream::roundTripTcp(const dns::Bytes& packet, dns::Bytes& reply, std::string& error) const {
    if (packet.size() > 0xFFFF) {
        error = "message is too large for TCP";
        return false;
    }
    // The DNSCrypt TCP leg can be tunnelled; its UDP leg cannot, and validateConfig rejects an
    // upstream proxy with a UDP-only DNSCrypt server instead of leaking around it.
    Socket tcp = upstreamProxy().enabled
        ? openProxyTunnel(upstreamProxy(), numericServerHost(), numericServerPort(), error)
        : openConnected(server_, serverLength_, SOCK_STREAM, IPPROTO_TCP, error);
    if (!tcp.valid()) {
        return false;
    }
    dns::Bytes framed = {static_cast<uint8_t>(packet.size() >> 8), static_cast<uint8_t>(packet.size())};
    framed.insert(framed.end(), packet.begin(), packet.end());
    if (!sendAll(tcp.get(), framed.data(), framed.size())) {
        error = "cannot send to DNSCrypt server over TCP";
        return false;
    }

    uint8_t prefix[2] = {};
    if (!recvAll(tcp.get(), prefix, sizeof(prefix))) {
        error = "no reply from DNSCrypt server over TCP";
        return false;
    }
    const size_t length = (static_cast<size_t>(prefix[0]) << 8) | prefix[1];
    if (length == 0) {
        error = "empty reply from DNSCrypt server over TCP";
        return false;
    }
    reply.resize(length);
    if (!recvAll(tcp.get(), reply.data(), length)) {
        error = "incomplete reply from DNSCrypt server over TCP";
        return false;
    }
    return true;
}

// Caller must hold mutex_.
bool DnsCryptUpstream::fetchCertificate(std::string& error) {
    uint16_t id = 0;
    randombytes_buf(&id, sizeof(id));
    const dns::Bytes query = buildTxtQuery(stamp_.providerName, id);
    const auto matchesId = [id](const dns::Bytes& p) { return dns::isResponseFor(p, id); };

    for (const bool overTcp : {false, true}) {
        dns::Bytes reply;
        dns::Bytes cert;
        std::string why;
        const bool received = overTcp ? roundTripTcp(query, reply, why)
                                      : roundTripUdp(query, matchesId, reply, why);
        if (!received) {
            error = why;
            continue;
        }
        if (!findTxtCertificate(reply, id, cert)) {
            error = "no DNSCrypt certificate in the reply from the server";
            continue;
        }
        if (acceptCertificate(cert, error)) {
            return true;
        }
    }
    return false;
}

// Caller must hold mutex_. Verifies the certificate signature and validity window, then stores its keys.
bool DnsCryptUpstream::acceptCertificate(const dns::Bytes& cert, std::string& error) {
    if (cert.size() < kCertBytes || std::memcmp(cert.data(), "DNSC", 4) != 0) {
        error = "malformed DNSCrypt certificate";
        return false;
    }
    const uint16_t esVersion = readU16(cert, 4);
    if (esVersion != 1 && esVersion != 2) {
        error = "unsupported DNSCrypt encryption version";
        return false;
    }
    if (crypto_sign_verify_detached(cert.data() + 8, cert.data() + kSignedOffset, kCertBytes - kSignedOffset,
                                    stamp_.publicKey.data()) != 0) {
        error = "DNSCrypt certificate signature is invalid";
        return false;
    }
    const uint64_t start = readU32(cert, 116);
    const uint64_t end = readU32(cert, 120);
    const uint64_t now = unixNow();
    if (now < start || now > end) {
        error = "DNSCrypt certificate is not valid at this time";
        return false;
    }

    std::copy(cert.begin() + 72, cert.begin() + 104, resolverPk_.begin());
    std::copy(cert.begin() + 104, cert.begin() + 112, clientMagic_.begin());
    esVersion_ = esVersion;
    certificateEnd_ = end;
    haveCertificate_ = true;
    return true;
}
