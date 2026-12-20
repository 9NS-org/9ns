// DNSCrypt wire and certificate helpers

#include "transports/DnsCryptWire.h"
#include <chrono>
#include <cstring>
#include <string>
#include <vector>
namespace dnscrypt_detail {

uint16_t readU16(const dns::Bytes& p, size_t off) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[off]) << 8) | p[off + 1]);
}

uint32_t readU32(const dns::Bytes& p, size_t off) {
    return (static_cast<uint32_t>(p[off]) << 24) | (static_cast<uint32_t>(p[off + 1]) << 16) |
           (static_cast<uint32_t>(p[off + 2]) << 8) | static_cast<uint32_t>(p[off + 3]);
}

uint64_t unixNow() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
            .count());
}
void padQuery(dns::Bytes& packet) {
    packet.push_back(0x80);
    size_t target = (packet.size() + 63) / 64 * 64;
    target = (std::max)(target, kMinQueryPadded);
    packet.resize(target, 0);
}
bool unpad(dns::Bytes& packet) {
    size_t end = packet.size();
    while (end > 0 && packet[end - 1] == 0) {
        --end;
    }
    if (end == 0 || packet[end - 1] != 0x80) {
        return false;
    }
    packet.resize(end - 1);
    return true;
}
bool skipName(const dns::Bytes& p, size_t& pos) {
    for (;;) {
        if (pos >= p.size()) {
            return false;
        }
        const uint8_t len = p[pos];
        if (len == 0) {
            pos += 1;
            return true;
        }
        if ((len & 0xC0) == 0xC0) {
            if (pos + 2 > p.size()) {
                return false;
            }
            pos += 2;
            return true;
        }
        if ((len & 0xC0) != 0) {
            return false;
        }
        pos += 1 + static_cast<size_t>(len);
    }
}
dns::Bytes buildTxtQuery(const std::string& name, uint16_t id) {
    dns::Bytes packet = {static_cast<uint8_t>(id >> 8), static_cast<uint8_t>(id), 0x01, 0x00, 0x00, 0x01,
                         0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    size_t start = 0;
    while (start < name.size()) {
        size_t dot = name.find('.', start);
        if (dot == std::string::npos) {
            dot = name.size();
        }
        const size_t length = dot - start;
        if (length == 0 || length > 63) {
            throw std::runtime_error("invalid DNS name '" + name + "'");
        }
        packet.push_back(static_cast<uint8_t>(length));
        const std::string label = name.substr(start, length);
        packet.insert(packet.end(), label.begin(), label.end());
        start = dot + 1;
    }
    packet.push_back(0);
    packet.insert(packet.end(), {0x00, 0x10, 0x00, 0x01});  // TXT, class IN
    return packet;
}
bool findTxtCertificate(const dns::Bytes& reply, uint16_t id, dns::Bytes& cert) {
    if (reply.size() < dns::kHeaderSize || !dns::isResponseFor(reply, id)) {
        return false;
    }
    uint8_t rcode = 0;
    if (!dns::responseCode(reply, rcode) || rcode != dns::kRcodeNoError) {
        return false;
    }
    const size_t questions = readU16(reply, 4);
    const size_t answers = readU16(reply, 6);
    size_t pos = dns::kHeaderSize;
    for (size_t i = 0; i < questions; ++i) {
        if (!skipName(reply, pos) || pos + 4 > reply.size()) {
            return false;
        }
        pos += 4;
    }
    for (size_t i = 0; i < answers; ++i) {
        if (!skipName(reply, pos) || pos + 10 > reply.size()) {
            return false;
        }
        const uint16_t type = readU16(reply, pos);
        const size_t length = readU16(reply, pos + 8);
        pos += 10;
        if (pos + length > reply.size()) {
            return false;
        }
        if (type == kTypeTxt) {
            size_t offset = pos;
            const size_t end = pos + length;
            while (offset < end) {
                const size_t textLength = reply[offset];
                if (offset + 1 + textLength > end) {
                    break;
                }
                if (textLength >= kCertBytes && std::memcmp(&reply[offset + 1], "DNSC", 4) == 0) {
                    cert.assign(reply.begin() + static_cast<std::ptrdiff_t>(offset + 1),
                                reply.begin() + static_cast<std::ptrdiff_t>(offset + 1 + textLength));
                    return true;
                }
                offset += 1 + textLength;
            }
        }
        pos += length;
    }
    return false;
}

}
