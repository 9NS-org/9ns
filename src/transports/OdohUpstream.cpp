#include "transports/OdohUpstream.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/hpke.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/wire/DnsMessage.h"
#include "core/shared/Text.h"

#include "transports/OdohCrypto.h"
#include "transports/OdohHttp.h"

namespace {

constexpr uint16_t kOdohVersion = 0x0001;
constexpr size_t kKeyIdLen = 32;   // Nh of HKDF-SHA256
constexpr size_t kQueryPadBlock = 128;
constexpr auto kConfigTtl = std::chrono::seconds(300);

const char kMediaType[] = "application/oblivious-dns-message";
const char kConfigPath[] = "/.well-known/odohconfigs";
const char kHpkeInfoQuery[] = "odoh query";
const char kLabelResponse[] = "odoh response";
const char kLabelKeyId[] = "odoh key id";
const char kLabelKey[] = "odoh key";
const char kLabelNonce[] = "odoh nonce";


}  // namespace

using namespace odoh_detail;

std::shared_ptr<const OdohConfigSnapshot> OdohConfigSlot::fresh(std::chrono::milliseconds maxAge) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (snapshot_ && std::chrono::steady_clock::now() - published_ < maxAge) {
        return snapshot_;
    }
    return nullptr;
}

void OdohConfigSlot::publish(std::shared_ptr<const OdohConfigSnapshot> snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    snapshot_ = std::move(snapshot);
    if (snapshot_) {
        published_ = std::chrono::steady_clock::now();
    }
}

struct OdohUpstream::Impl {
    Url target;
    Url proxy;
    bool useProxy = false;
    std::vector<std::string> bootstrapIps;
    // Copied from the owning Upstream once create() applies the configuration.
    UpstreamProxyConfig upstreamProxy;

    // Serializes configuration refreshes so only one fetch runs at a time, as
    // before; the slot's own mutex guards only the snapshot swap.
    std::mutex refreshMutex;
    OdohConfigSlot configSlot;

    // Fetches and parses the target's ObliviousDoHConfigs into a new immutable
    // snapshot, picking the first usable suite. Returns null on failure.
    std::shared_ptr<const OdohConfigSnapshot> loadConfig(std::string& error);
    // Returns a fresh snapshot, refreshing the target key configuration first
    // when it is stale; keys rotate regularly.
    std::shared_ptr<const OdohConfigSnapshot> ensureConfig(std::string& error);
};

OdohUpstream::OdohUpstream(std::string name, const std::string& targetUrl, const std::string& proxyUrl,
                           std::vector<std::string> bootstrapIps)
    : Upstream(std::move(name), "odoh"), impl_(new Impl) {
    std::string error;
    if (!parseUrl(targetUrl, impl_->target, error)) {
        throw std::runtime_error(error);
    }
    if (!proxyUrl.empty()) {
        if (!parseUrl(proxyUrl, impl_->proxy, error)) {
            throw std::runtime_error("ODoH proxy: " + error);
        }
        impl_->useProxy = true;
    }
    impl_->bootstrapIps = std::move(bootstrapIps);
}

OdohUpstream::~OdohUpstream() = default;

void OdohUpstream::onUpstreamProxyChanged() { impl_->upstreamProxy = upstreamProxy(); }

std::shared_ptr<const OdohConfigSnapshot> OdohUpstream::Impl::loadConfig(std::string& error) {
    Url configUrl = target;
    configUrl.path = widen(kConfigPath);
    configUrl.path8 = kConfigPath;

    unsigned long status = 0;
    std::vector<uint8_t> body;
    if (!httpRequest(configUrl, L"GET", kMediaType, nullptr, bootstrapIps, upstreamProxy, status, body, error)) {
        return nullptr;
    }
    if (status != 200) {
        error = "ODoH config fetch returned HTTP status " + std::to_string(status);
        return nullptr;
    }

    Reader outer(body.data(), body.size());
    const uint8_t* configs = nullptr;
    size_t configsLen = 0;
    if (!outer.lengthPrefixed(configs, configsLen)) {
        error = "ODoH config list is truncated";
        return nullptr;
    }

    Reader list(configs, configsLen);
    while (list.remaining() > 0) {
        uint16_t version = 0;
        uint16_t length = 0;
        const uint8_t* contents = nullptr;
        if (!list.u16(version) || !list.u16(length) || !list.bytes(length, contents)) {
            error = "ODoH config entry is truncated";
            return nullptr;
        }
        if (version != kOdohVersion) {
            continue;
        }
        Reader fields(contents, length);
        uint16_t kem = 0;
        uint16_t kdf = 0;
        uint16_t aead = 0;
        const uint8_t* key = nullptr;
        size_t keyLenField = 0;
        if (!fields.u16(kem) || !fields.u16(kdf) || !fields.u16(aead) ||
            !fields.lengthPrefixed(key, keyLenField)) {
            error = "ODoH config contents are truncated";
            return nullptr;
        }
        if (kem != OSSL_HPKE_KEM_ID_X25519 || kdf != OSSL_HPKE_KDF_ID_HKDF_SHA256) {
            continue;
        }
        const EVP_CIPHER* cipherChoice = nullptr;
        size_t nKey = 0;
        if (aead == OSSL_HPKE_AEAD_ID_AES_GCM_128) {
            cipherChoice = EVP_aes_128_gcm();
            nKey = 16;
        } else if (aead == OSSL_HPKE_AEAD_ID_CHACHA_POLY1305) {
            cipherChoice = EVP_chacha20_poly1305();
            nKey = 32;
        } else {
            continue;
        }

        // Build a complete immutable snapshot; it is published as a whole so an
        // in-flight exchange never sees mixed old/new key state.
        auto next = std::make_shared<OdohConfigSnapshot>();
        next->suite = {kem, kdf, aead};
        next->targetKey.assign(key, key + keyLenField);
        next->cipher = cipherChoice;
        next->keyLen = nKey;

        // The serialized ObliviousDoHConfigContents derives the key id.
        uint8_t prk[32] = {};
        hkdfExtract({}, contents, length, prk);
        next->keyId.resize(kKeyIdLen);
        if (!hkdfExpand(prk, kLabelKeyId, next->keyId.data(), next->keyId.size())) {
            error = "cannot derive the ODoH key id";
            return nullptr;
        }
        return next;
    }
    error = "ODoH target offers no supported key configuration";
    return nullptr;
}

std::shared_ptr<const OdohConfigSnapshot> OdohUpstream::Impl::ensureConfig(std::string& error) {
    // One refresh at a time, as before: this lock serializes fetches while the
    // slot's own mutex only guards the snapshot swap.
    std::lock_guard<std::mutex> refreshLock(refreshMutex);
    std::shared_ptr<const OdohConfigSnapshot> config = configSlot.fresh(kConfigTtl);
    if (config) {
        return config;
    }
    config = loadConfig(error);
    configSlot.publish(config);  // a failed refresh forgets the configuration
    return config;
}

bool OdohUpstream::exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) {
    if (query.size() < dns::kHeaderSize || query.size() > 0xFFFF) {
        error = "query length is out of range";
        return false;
    }
    // One immutable snapshot drives the whole exchange (encap, seal, export and
    // open); a refresh that lands mid-exchange publishes a new snapshot instead
    // of changing the parameters this exchange reads.
    const std::shared_ptr<const OdohConfigSnapshot> config = impl_->ensureConfig(error);
    if (!config) {
        return false;
    }

    // ObliviousDoHMessagePlaintext: dns_message, padding (RFC 8467 zero padding to 128).
    std::vector<uint8_t> plain;
    appendU16(plain, static_cast<uint16_t>(query.size()));
    plain.insert(plain.end(), query.begin(), query.end());
    const size_t used = plain.size() + 2;
    const size_t pad = (used % kQueryPadBlock == 0) ? 0 : kQueryPadBlock - used % kQueryPadBlock;
    appendU16(plain, static_cast<uint16_t>(pad));
    plain.insert(plain.end(), pad, 0);

    // HPKE-seal the plaintext to the target's public key ("odoh query").
    OSSL_HPKE_CTX* hpke = OSSL_HPKE_CTX_new(OSSL_HPKE_MODE_BASE, config->suite, OSSL_HPKE_ROLE_SENDER, nullptr,
                                            nullptr);
    if (!hpke) {
        error = "cannot create the HPKE context";
        return false;
    }
    std::vector<uint8_t> enc(64);
    size_t encLen = enc.size();
    const bool encapped =
        OSSL_HPKE_encap(hpke, enc.data(), &encLen, config->targetKey.data(), config->targetKey.size(),
                        reinterpret_cast<const unsigned char*>(kHpkeInfoQuery), sizeof(kHpkeInfoQuery) - 1) == 1;
    std::vector<uint8_t> aad;
    aad.push_back(0x01);
    appendU16(aad, static_cast<uint16_t>(config->keyId.size()));
    aad.insert(aad.end(), config->keyId.begin(), config->keyId.end());
    std::vector<uint8_t> ct(plain.size() + 32);
    size_t ctLen = ct.size();
    const bool sealed = encapped && OSSL_HPKE_seal(hpke, ct.data(), &ctLen, aad.data(), aad.size(), plain.data(),
                                                   plain.size()) == 1;
    if (!sealed) {
        OSSL_HPKE_CTX_free(hpke);
        error = "cannot encrypt the ODoH query";
        return false;
    }
    enc.resize(encLen);
    ct.resize(ctLen);

    // ObliviousDoHMessage for a query.
    std::vector<uint8_t> message;
    message.push_back(0x01);
    appendU16(message, static_cast<uint16_t>(config->keyId.size()));
    message.insert(message.end(), config->keyId.begin(), config->keyId.end());
    std::vector<uint8_t> encrypted = enc;
    encrypted.insert(encrypted.end(), ct.begin(), ct.end());
    appendU16(message, static_cast<uint16_t>(encrypted.size()));
    message.insert(message.end(), encrypted.begin(), encrypted.end());

    // Send to the relay (targethost/targetpath parameters) or to the target directly.
    Url endpoint = impl_->target;
    if (impl_->useProxy) {
        endpoint = impl_->proxy;
        std::string separator = (endpoint.path8.find('?') == std::string::npos) ? "?" : "&";
        endpoint.path8 += separator + "targethost=" + urlEncode(impl_->target.host8) +
                          "&targetpath=" + urlEncode(impl_->target.path8);
        endpoint.path = widen(endpoint.path8);
    }

    unsigned long status = 0;
    std::vector<uint8_t> body;
    if (!httpRequest(endpoint, L"POST", kMediaType, &message, impl_->bootstrapIps, impl_->upstreamProxy,
                     status, body, error)) {
        OSSL_HPKE_CTX_free(hpke);
        return false;
    }
    if (status != 200) {
        OSSL_HPKE_CTX_free(hpke);
        error = "ODoH server replied with HTTP status " + std::to_string(status);
        return false;
    }

    // ObliviousDoHMessage for a response: message_type, resp_nonce, ciphertext.
    Reader reader(body.data(), body.size());
    uint8_t messageType = 0;
    const uint8_t* respNoncePtr = nullptr;
    size_t respNonceLen = 0;
    const uint8_t* encryptedPtr = nullptr;
    size_t encryptedLen = 0;
    if (!reader.u8(messageType) || messageType != 0x02 || !reader.lengthPrefixed(respNoncePtr, respNonceLen) ||
        !reader.lengthPrefixed(encryptedPtr, encryptedLen)) {
        OSSL_HPKE_CTX_free(hpke);
        error = "ODoH response message is malformed";
        return false;
    }
    std::vector<uint8_t> respNonce(respNoncePtr, respNoncePtr + respNonceLen);
    std::vector<uint8_t> respCipher(encryptedPtr, encryptedPtr + encryptedLen);

    // derive_secrets: response key and nonce come from the exported secret (RFC 9230, 6.2).
    std::vector<uint8_t> secret(config->keyLen);
    if (OSSL_HPKE_export(hpke, secret.data(), secret.size(), reinterpret_cast<const unsigned char*>(kLabelResponse),
                         sizeof(kLabelResponse) - 1) != 1) {
        OSSL_HPKE_CTX_free(hpke);
        error = "cannot derive the ODoH response secret";
        return false;
    }
    OSSL_HPKE_CTX_free(hpke);

    std::vector<uint8_t> salt = plain;
    appendU16(salt, static_cast<uint16_t>(respNonce.size()));
    salt.insert(salt.end(), respNonce.begin(), respNonce.end());
    uint8_t prk[32] = {};
    hkdfExtract(salt, secret.data(), secret.size(), prk);
    std::vector<uint8_t> aeadKey(config->keyLen);
    uint8_t aeadNonce[12] = {};
    if (!hkdfExpand(prk, kLabelKey, aeadKey.data(), aeadKey.size()) ||
        !hkdfExpand(prk, kLabelNonce, aeadNonce, sizeof(aeadNonce))) {
        error = "cannot derive the ODoH response keys";
        return false;
    }

    std::vector<uint8_t> responseAad;
    responseAad.push_back(0x02);
    appendU16(responseAad, static_cast<uint16_t>(respNonce.size()));
    responseAad.insert(responseAad.end(), respNonce.begin(), respNonce.end());

    std::vector<uint8_t> plainResponse;
    const std::vector<uint8_t> nonce(aeadNonce, aeadNonce + sizeof(aeadNonce));
    if (!aeadOpen(config->cipher, aeadKey, nonce, responseAad, respCipher, plainResponse, error)) {
        return false;
    }

    Reader plainReader(plainResponse.data(), plainResponse.size());
    const uint8_t* dnsMessage = nullptr;
    size_t dnsLen = 0;
    const uint8_t* padding = nullptr;
    size_t padLen = 0;
    if (!plainReader.lengthPrefixed(dnsMessage, dnsLen) || !plainReader.lengthPrefixed(padding, padLen)) {
        error = "ODoH response plaintext is malformed";
        return false;
    }
    for (size_t i = 0; i < padLen; ++i) {
        if (padding[i] != 0) {
            error = "ODoH response padding is invalid";
            return false;
        }
    }
    response.assign(dnsMessage, dnsMessage + dnsLen);
    if (response.size() < dns::kHeaderSize) {
        error = "ODoH reply is too short";
        return false;
    }
    const uint16_t id = static_cast<uint16_t>((query[0] << 8) | query[1]);
    if (!dns::isResponseFor(response, id)) {
        error = "ODoH reply does not match the query";
        return false;
    }
    return true;
}
