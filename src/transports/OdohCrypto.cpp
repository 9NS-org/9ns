// ODoH HPKE primitives

#include "transports/OdohCrypto.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
#include <openssl/evp.h>
#include <openssl/hmac.h>
namespace odoh_detail {
void hkdfExtract(const std::vector<uint8_t>& salt, const uint8_t* ikm, size_t ikmLen, uint8_t* prk) {
    unsigned int prkLen = 32;
    const uint8_t zeros[32] = {};
    const uint8_t* key = salt.empty() ? zeros : salt.data();
    const int keyLen = salt.empty() ? 32 : static_cast<int>(salt.size());
    HMAC(EVP_sha256(), key, keyLen, ikm, ikmLen, prk, &prkLen);
}
bool hkdfExpand(const uint8_t* prk, const std::string& info, uint8_t* out, size_t outLen) {
    if (outLen > 255 * 32) {
        return false;
    }
    std::vector<uint8_t> block;
    uint8_t previous[32];
    size_t previousLen = 0;
    size_t offset = 0;
    uint8_t counter = 1;
    while (offset < outLen) {
        block.assign(previous, previous + previousLen);
        block.insert(block.end(), info.begin(), info.end());
        block.push_back(counter++);
        unsigned int blockLen = 32;
        if (!HMAC(EVP_sha256(), prk, 32, block.data(), block.size(), previous, &blockLen)) {
            return false;
        }
        previousLen = blockLen;
        const size_t take = std::min<size_t>(blockLen, outLen - offset);
        std::memcpy(out + offset, previous, take);
        offset += take;
    }
    return true;
}
bool aeadOpen(const EVP_CIPHER* cipher, const std::vector<uint8_t>& key, const std::vector<uint8_t>& nonce,
              const std::vector<uint8_t>& aad, const std::vector<uint8_t>& ciphertext,
              std::vector<uint8_t>& out, std::string& error) {
    if (ciphertext.size() < 16) {
        error = "ODoH response is too short";
        return false;
    }
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        error = "cannot create cipher context";
        return false;
    }
    out.clear();
    out.resize(ciphertext.size() - 16);
    int written = 0;
    int finalWritten = 0;
    bool ok = EVP_DecryptInit_ex(ctx, cipher, nullptr, nullptr, nullptr) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(nonce.size()), nullptr) == 1 &&
              EVP_DecryptInit_ex(ctx, nullptr, nullptr, key.data(), nonce.data()) == 1 &&
              EVP_DecryptUpdate(ctx, nullptr, &written, aad.data(), static_cast<int>(aad.size())) == 1 &&
              EVP_DecryptUpdate(ctx, out.data(), &written, ciphertext.data(),
                                static_cast<int>(ciphertext.size() - 16)) == 1;
    if (ok) {
        out.resize(written);
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, 16,
                            const_cast<uint8_t*>(ciphertext.data() + ciphertext.size() - 16));
        ok = EVP_DecryptFinal_ex(ctx, out.data() + written, &finalWritten) == 1;
        if (ok) {
            out.resize(written + finalWritten);
        }
    }
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        error = "ODoH response failed to decrypt";
        out.clear();
    }
    return ok;
}

}
