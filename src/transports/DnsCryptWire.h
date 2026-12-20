#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <sodium.h>
#include "core/wire/DnsMessage.h"
namespace dnscrypt_detail {

constexpr uint16_t kDefaultPort = 443;
constexpr size_t kMinQueryPadded = 256;   // padded queries are at least this long
constexpr size_t kMaxUdpReply = 4096;
constexpr size_t kCertBytes = 124;        // magic 4, es-version 2, minor 2, signature 64, signed part 52
constexpr size_t kSignedOffset = 72;      // the signature covers bytes 72 to the end of the certificate
constexpr size_t kReplyHeaderBytes = 8 + crypto_box_NONCEBYTES;  // resolver magic + nonce
constexpr std::array<uint8_t, 8> kResolverMagic = {0x72, 0x36, 0x66, 0x6e, 0x76, 0x57, 0x6a, 0x38};  // "r6fnvWj8"
constexpr uint16_t kTypeTxt = 16;


uint16_t readU16(const dns::Bytes& p, size_t off);
uint32_t readU32(const dns::Bytes& p, size_t off);
uint64_t unixNow();
void padQuery(dns::Bytes& packet);
bool unpad(dns::Bytes& packet);
bool skipName(const dns::Bytes& p, size_t& pos);
dns::Bytes buildTxtQuery(const std::string& name, uint16_t id);
bool findTxtCertificate(const dns::Bytes& reply, uint16_t id, dns::Bytes& cert);

}
