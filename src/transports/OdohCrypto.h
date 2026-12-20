#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <openssl/evp.h>
namespace odoh_detail {

class Reader {
public:
    explicit Reader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    bool u16(uint16_t& out) {
        if (size_ - pos_ < 2) {
            return false;
        }
        out = static_cast<uint16_t>((data_[pos_] << 8) | data_[pos_ + 1]);
        pos_ += 2;
        return true;
    }

    bool u8(uint8_t& out) {
        if (pos_ >= size_) {
            return false;
        }
        out = data_[pos_++];
        return true;
    }

    bool bytes(size_t count, const uint8_t*& out) {
        if (count > size_ - pos_) {
            return false;
        }
        out = data_ + pos_;
        pos_ += count;
        return true;
    }

    // A two-byte length prefix followed by that many bytes.
    bool lengthPrefixed(const uint8_t*& out, size_t& length) {
        uint16_t prefix = 0;
        if (!u16(prefix)) {
            return false;
        }
        length = prefix;
        return bytes(length, out);
    }

    size_t remaining() const { return size_ - pos_; }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};


inline void appendU16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value));
}
void hkdfExtract(const std::vector<uint8_t>& salt, const uint8_t* ikm, size_t ikmLen, uint8_t* prk);
bool hkdfExpand(const uint8_t* prk, const std::string& info, uint8_t* out, size_t outLen);
bool aeadOpen(const EVP_CIPHER* cipher, const std::vector<uint8_t>& key, const std::vector<uint8_t>& nonce,
              const std::vector<uint8_t>& aad, const std::vector<uint8_t>& ciphertext,
              std::vector<uint8_t>& out, std::string& error);

} 
