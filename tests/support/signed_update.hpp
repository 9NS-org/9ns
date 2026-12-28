#pragma once


#include <openssl/evp.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ninetest {

struct Ed25519Keypair {
  std::string public_key_hex;
  std::string private_key_der;
};

inline std::string to_hex(const unsigned char* bytes, std::size_t n) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(n * 2);
  for (std::size_t i = 0; i < n; ++i) {
    out.push_back(kHex[bytes[i] >> 4]);
    out.push_back(kHex[bytes[i] & 0x0f]);
  }
  return out;
}

inline std::optional<std::array<unsigned char, 32>> from_hex32(std::string_view hex) {
  if (hex.size() != 64) return std::nullopt;
  std::array<unsigned char, 32> out{};
  for (std::size_t i = 0; i < 32; ++i) {
    auto nib = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return c - 'a' + 10;
      if (c >= 'A' && c <= 'F') return c - 'A' + 10;
      return -1;
    };
    const int hi = nib(hex[2 * i]);
    const int lo = nib(hex[2 * i + 1]);
    if (hi < 0 || lo < 0) return std::nullopt;
    out[i] = static_cast<unsigned char>((hi << 4) | lo);
  }
  return out;
}

inline std::optional<Ed25519Keypair> generate_ed25519_keypair() {
  EVP_PKEY_CTX* gen = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr);
  if (!gen) return std::nullopt;
  EVP_PKEY* pkey = nullptr;
  if (EVP_PKEY_keygen_init(gen) != 1 || EVP_PKEY_keygen(gen, &pkey) != 1) {
    EVP_PKEY_CTX_free(gen);
    return std::nullopt;
  }
  EVP_PKEY_CTX_free(gen);

  unsigned char pub[32]{};
  std::size_t publen = sizeof(pub);
  if (EVP_PKEY_get_raw_public_key(pkey, pub, &publen) != 1 || publen != sizeof(pub)) {
    EVP_PKEY_free(pkey);
    return std::nullopt;
  }
  unsigned char priv[32]{};
  std::size_t privlen = sizeof(priv);
  const bool ok = EVP_PKEY_get_raw_private_key(pkey, priv, &privlen) == 1 && privlen == sizeof(priv);
  EVP_PKEY_free(pkey);
  if (!ok) return std::nullopt;
  return Ed25519Keypair{to_hex(pub, sizeof(pub)), to_hex(priv, sizeof(priv))};
}

inline std::optional<std::string> ed25519_sign_hex(std::string_view priv_hex,
                                                   std::string_view message) {
  const auto priv = from_hex32(priv_hex);
  if (!priv) return std::nullopt;
  EVP_PKEY* pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, priv->data(), priv->size());
  if (!pkey) return std::nullopt;
  EVP_MD_CTX* ctx = EVP_MD_CTX_new();
  if (!ctx) {
    EVP_PKEY_free(pkey);
    return std::nullopt;
  }
  std::array<unsigned char, 64> sig{};
  std::size_t siglen = sig.size();
  const bool ok = EVP_DigestSignInit(ctx, nullptr, nullptr, nullptr, pkey) == 1 &&
                  EVP_DigestSign(ctx, sig.data(), &siglen,
                                 reinterpret_cast<const unsigned char*>(message.data()),
                                 message.size()) == 1 &&
                  siglen == sig.size();
  EVP_MD_CTX_free(ctx);
  EVP_PKEY_free(pkey);
  if (!ok) return std::nullopt;
  return to_hex(sig.data(), siglen);
}

}
