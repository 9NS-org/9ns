#pragma once


#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/service.hpp"
#include "dns/dns.hpp"

namespace nine::dnssec {

enum class Validation : std::uint8_t { secure, insecure, bogus, indeterminate };

std::string_view validation_name(Validation v) noexcept;

struct Dnskey {
  std::string owner;
  std::uint16_t flags = 0;
  std::uint8_t protocol = 3;
  std::uint8_t algorithm = 0;
  std::vector<std::uint8_t> key;
  std::vector<std::uint8_t> rdata;

  [[nodiscard]] bool revoked() const noexcept { return (flags & 0x0080) != 0; }
  [[nodiscard]] std::uint16_t key_tag() const;
};

struct Rrsig {
  std::string owner;
  std::uint16_t type_covered = 0;
  std::uint8_t algorithm = 0;
  std::uint8_t labels = 0;
  std::uint32_t original_ttl = 0;
  std::uint32_t expiration = 0;
  std::uint32_t inception = 0;
  std::uint16_t key_tag = 0;
  std::string signer;
  std::vector<std::uint8_t> signature;
  std::vector<std::uint8_t> rdata_prefix;
};

struct Ds {
  std::string owner;
  std::uint16_t key_tag = 0;
  std::uint8_t algorithm = 0;
  std::uint8_t digest_type = 0;
  std::vector<std::uint8_t> digest;
};

std::optional<Dnskey> parse_dnskey(const dns::Record& rec);
std::optional<Rrsig> parse_rrsig(const dns::Record& rec);
std::optional<Ds> parse_ds(const dns::Record& rec);

std::uint16_t dnskey_key_tag(const std::vector<std::uint8_t>& rdata);

std::optional<std::vector<std::uint8_t>> ds_digest(std::uint8_t digest_type, std::string_view owner,
                                                   const std::vector<std::uint8_t>& key_rdata);

std::optional<std::vector<std::uint8_t>> canonical_rrset_data(const std::vector<dns::Record>& rrset,
                                                              const Rrsig& rrsig);

Result<> verify_rrset(const std::vector<dns::Record>& rrset, const Rrsig& rrsig, const Dnskey& key,
                      std::chrono::system_clock::time_point now);

Validation
validate_response(const dns::Message& response, const std::vector<dns::Record>& ds_anchors = {},
                  std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

int canonical_name_cmp(std::string_view a, std::string_view b);

std::vector<std::uint16_t> parse_type_bitmap(std::span<const std::uint8_t> bitmap);

std::optional<std::vector<std::uint8_t>> nsec3_hashed_name(std::string_view name,
                                                           std::uint16_t iterations,
                                                           std::span<const std::uint8_t> salt,
                                                           std::uint8_t hash_algorithm = 1);

Validation
validate_denial(const dns::Message& response, const std::vector<dns::Record>& ds_anchors = {},
                std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

struct TrustAnchor {
  std::optional<Ds> ds;
  std::optional<Dnskey> dnskey;
};

Result<TrustAnchor> parse_trust_anchor(std::string_view line);

Validation
validate_chain(const dns::Message& response, const std::vector<TrustAnchor>& anchors,
               std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

using RecordFetch = std::function<std::optional<std::vector<dns::Record>>(std::string_view name,
                                                                          std::uint16_t type)>;

Validation
validate_live(const dns::Message& response, const std::vector<TrustAnchor>& anchors,
              const RecordFetch& fetch,
              std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

const std::vector<std::string>& builtin_root_anchors();

Validation
validate_from_anchor(const dns::Message& response, const std::vector<TrustAnchor>& anchors,
                     const RecordFetch& fetch,
                     std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

}
