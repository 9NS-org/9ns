#include "dns/dnssec.hpp"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/ecdsa.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/params.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <utility>

namespace nine::dnssec {
namespace {

using EvpPkeyCtx = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using EvpMdCtx = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
using EvpPkey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Bn = std::unique_ptr<BIGNUM, decltype(&BN_free)>;
using EcdsaSig = std::unique_ptr<ECDSA_SIG, decltype(&ECDSA_SIG_free)>;

std::string lower_of(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool name_eq(std::string_view a, std::string_view b) {
  const auto norm = [](std::string_view s) {
    std::string out = lower_of(s);
    if (!out.empty() && out.back() == '.') out.pop_back();
    return out;
  };
  return norm(a) == norm(b);
}

std::string strip_dot(std::string_view name) {
  std::string out(name);
  if (!out.empty() && out.back() == '.') out.pop_back();
  return out;
}

std::vector<std::string> labels_of(std::string_view name) {
  std::string_view n = name;
  if (!n.empty() && n.back() == '.') n.remove_suffix(1);
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start < n.size()) {
    const auto dot = n.find('.', start);
    out.emplace_back(dot == std::string_view::npos ? n.substr(start)
                                                   : n.substr(start, dot - start));
    if (dot == std::string_view::npos) break;
    start = dot + 1;
  }
  return out;
}

std::vector<std::uint8_t> canonical_owner_wire(std::string_view name) {
  return dns::encode_name(lower_of(strip_dot(name)));
}

bool lower_name_at(std::vector<std::uint8_t>& data, std::size_t& offset) {
  while (offset < data.size()) {
    const std::uint8_t len = data[offset];
    ++offset;
    if (len == 0) return true;
    if ((len & 0xC0) != 0 || offset + len > data.size()) return false;
    for (std::size_t i = 0; i < len; ++i) {
      data[offset + i] =
          static_cast<std::uint8_t>(std::tolower(static_cast<unsigned char>(data[offset + i])));
    }
    offset += len;
  }
  return false;
}

std::vector<std::uint8_t> canonical_rdata(const dns::Record& rec) {
  std::vector<std::uint8_t> out = rec.rdata;
  std::size_t off = 0;
  const auto skip = [&off](std::size_t n) { off += n; };
  switch (rec.type) {
    case 2:
    case 3:
    case 4:
    case 5:
    case 7:
    case 8:
    case 9:
    case 12:
    case 39:
      (void)lower_name_at(out, off);
      break;
    case 6:
      (void)lower_name_at(out, off);
      (void)lower_name_at(out, off);
      break;
    case 15:
    case 18:
    case 21:
    case 36:
      skip(2);
      (void)lower_name_at(out, off);
      break;
    case 33:
      skip(6);
      (void)lower_name_at(out, off);
      break;
    case 35: {
      skip(4);
      for (int i = 0; i < 3 && off < out.size(); ++i) {
        const std::size_t len = out[off++];
        off += len;
      }
      (void)lower_name_at(out, off);
      break;
    }
    case 47:
      (void)lower_name_at(out, off);
      break;
    case 64:
    case 65:
      skip(2);
      (void)lower_name_at(out, off);
      break;
    default:
      break;
  }
  return out;
}

void put_be16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v >> 8));
  out.push_back(static_cast<std::uint8_t>(v & 0xff));
}

void put_be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  out.push_back(static_cast<std::uint8_t>(v >> 24));
  out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xff));
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
  out.push_back(static_cast<std::uint8_t>(v & 0xff));
}

bool supported_algorithm(std::uint8_t alg) {
  switch (alg) {
    case 5:
    case 7:
    case 8:
    case 10:
    case 13:
    case 14:
    case 15:
    case 16:
      return true;
    default:
      return false;
  }
}

Result<EvpPkey> rsa_pkey_from_dnskey(const std::vector<std::uint8_t>& key) {
  if (key.empty()) return std::unexpected("dnssec: empty RSA key");
  std::size_t off = 0;
  std::size_t exp_len = key[0];
  off = 1;
  if (exp_len == 0) {
    if (key.size() < 3) return std::unexpected("dnssec: truncated RSA exponent length");
    exp_len = (static_cast<std::size_t>(key[1]) << 8) | key[2];
    off = 3;
  }
  if (off + exp_len > key.size() || off + exp_len == key.size()) {
    return std::unexpected("dnssec: malformed RSA key");
  }
  Bn e(BN_bin2bn(key.data() + off, static_cast<int>(exp_len), nullptr), &BN_free);
  Bn n(BN_bin2bn(key.data() + off + exp_len, static_cast<int>(key.size() - off - exp_len), nullptr),
       &BN_free);
  if (!e || !n) return std::unexpected("dnssec: invalid RSA numbers");

  EvpPkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr), &EVP_PKEY_CTX_free);
  if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) <= 0) {
    return std::unexpected("dnssec: creating RSA key");
  }
  std::unique_ptr<OSSL_PARAM_BLD, decltype(&OSSL_PARAM_BLD_free)> bld(OSSL_PARAM_BLD_new(),
                                                                      &OSSL_PARAM_BLD_free);
  if (!bld || OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_N, n.get()) <= 0 ||
      OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_RSA_E, e.get()) <= 0) {
    return std::unexpected("dnssec: building RSA parameters");
  }
  std::unique_ptr<OSSL_PARAM, decltype(&OSSL_PARAM_free)> params(OSSL_PARAM_BLD_to_param(bld.get()),
                                                                 &OSSL_PARAM_free);
  if (!params) return std::unexpected("dnssec: converting RSA parameters");
  EVP_PKEY* raw = nullptr;
  if (EVP_PKEY_fromdata(ctx.get(), &raw, EVP_PKEY_PUBLIC_KEY, params.get()) <= 0 ||
      raw == nullptr) {
    return std::unexpected("dnssec: loading RSA key");
  }
  return EvpPkey(raw, &EVP_PKEY_free);
}

Result<EvpPkey> name_pkey_fromdata(std::string_view name, const std::vector<OSSL_PARAM>& params) {
  EvpPkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, std::string(name).c_str(), nullptr),
                 &EVP_PKEY_CTX_free);
  if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) <= 0) {
    return std::unexpected("dnssec: creating key");
  }
  EVP_PKEY* raw = nullptr;
  if (EVP_PKEY_fromdata(ctx.get(), &raw, EVP_PKEY_PUBLIC_KEY,
                        const_cast<OSSL_PARAM*>(params.data())) <= 0 ||
      raw == nullptr) {
    return std::unexpected("dnssec: loading key");
  }
  return EvpPkey(raw, &EVP_PKEY_free);
}

Result<EvpPkey> ec_pkey_from_dnskey(std::uint8_t alg, const std::vector<std::uint8_t>& key) {
  const std::size_t want = alg == 13 ? 64 : 96;
  if (key.size() != want) return std::unexpected("dnssec: malformed ECDSA key");
  std::vector<std::uint8_t> point;
  point.reserve(key.size() + 1);
  point.push_back(0x04);
  point.insert(point.end(), key.begin(), key.end());
  const char* group = alg == 13 ? "prime256v1" : "secp384r1";
  OSSL_PARAM params[3];
  params[0] =
      OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME, const_cast<char*>(group), 0);
  params[1] =
      OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY, point.data(), point.size());
  params[2] = OSSL_PARAM_construct_end();
  return name_pkey_fromdata("EC", std::vector<OSSL_PARAM>(params, params + 3));
}

Result<EvpPkey> ed25519_pkey_from_dnskey(const std::vector<std::uint8_t>& key) {
  if (key.size() != 32) return std::unexpected("dnssec: malformed Ed25519 key");
  OSSL_PARAM params[2];
  params[0] = OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY,
                                                const_cast<std::uint8_t*>(key.data()), key.size());
  params[1] = OSSL_PARAM_construct_end();
  return name_pkey_fromdata("ED25519", std::vector<OSSL_PARAM>(params, params + 2));
}

Result<EvpPkey> ed448_pkey_from_dnskey(const std::vector<std::uint8_t>& key) {
  if (key.size() != 57) return std::unexpected("dnssec: malformed Ed448 key");
  OSSL_PARAM params[2];
  params[0] = OSSL_PARAM_construct_octet_string(OSSL_PKEY_PARAM_PUB_KEY,
                                                const_cast<std::uint8_t*>(key.data()), key.size());
  params[1] = OSSL_PARAM_construct_end();
  return name_pkey_fromdata("ED448", std::vector<OSSL_PARAM>(params, params + 2));
}

Result<EvpPkey> pkey_from_dnskey(const Dnskey& key) {
  switch (key.algorithm) {
    case 5:
    case 7:
    case 8:
    case 10:
      return rsa_pkey_from_dnskey(key.key);
    case 13:
    case 14:
      return ec_pkey_from_dnskey(key.algorithm, key.key);
    case 15:
      return ed25519_pkey_from_dnskey(key.key);
    case 16:
      return ed448_pkey_from_dnskey(key.key);
    default:
      return std::unexpected("dnssec: unsupported algorithm");
  }
}

const EVP_MD* digest_for_algorithm(std::uint8_t alg) {
  switch (alg) {
    case 5:
    case 7:
      return EVP_sha1();
    case 8:
    case 13:
      return EVP_sha256();
    case 10:
      return EVP_sha512();
    case 14:
      return EVP_sha384();
    default:
      return nullptr;
  }
}

Result<std::vector<std::uint8_t>> ecdsa_sig_to_der(std::uint8_t alg,
                                                   const std::vector<std::uint8_t>& sig) {
  const std::size_t want = alg == 13 ? 64 : 96;
  if (sig.size() != want) return std::unexpected("dnssec: malformed ECDSA signature");
  const std::size_t half = want / 2;
  Bn r(BN_bin2bn(sig.data(), static_cast<int>(half), nullptr), &BN_free);
  Bn s(BN_bin2bn(sig.data() + half, static_cast<int>(half), nullptr), &BN_free);
  if (!r || !s) return std::unexpected("dnssec: invalid ECDSA signature");
  EcdsaSig es(ECDSA_SIG_new(), &ECDSA_SIG_free);
  if (!es || ECDSA_SIG_set0(es.get(), r.release(), s.release()) != 1) {
    return std::unexpected("dnssec: building ECDSA signature");
  }
  const int len = i2d_ECDSA_SIG(es.get(), nullptr);
  if (len <= 0) return std::unexpected("dnssec: encoding ECDSA signature");
  std::vector<std::uint8_t> der(static_cast<std::size_t>(len));
  unsigned char* p = der.data();
  if (i2d_ECDSA_SIG(es.get(), &p) != len) {
    return std::unexpected("dnssec: encoding ECDSA signature");
  }
  return der;
}

bool ds_matches(const Ds& ds, const Dnskey& key) {
  if (ds.key_tag != key.key_tag() || ds.algorithm != key.algorithm ||
      !name_eq(ds.owner, key.owner)) {
    return false;
  }
  auto digest = ds_digest(ds.digest_type, key.owner, key.rdata);
  return digest.has_value() && *digest == ds.digest;
}

struct NsecRecord {
  const dns::Record* rec = nullptr;
  std::string owner;
  std::string next;
  std::vector<std::uint16_t> types;
};

std::optional<NsecRecord> parse_nsec(const dns::Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(dns::Type::NSEC)) return std::nullopt;
  const std::string_view wire(reinterpret_cast<const char*>(rec.rdata.data()), rec.rdata.size());
  std::size_t off = 0;
  auto next = dns::decode_name(wire, off);
  if (!next) return std::nullopt;
  NsecRecord out;
  out.rec = &rec;
  out.owner = rec.name;
  out.next = *next;
  out.types = parse_type_bitmap(
      std::span<const std::uint8_t>(rec.rdata).subspan(std::min(off, rec.rdata.size())));
  return out;
}

struct Nsec3Record {
  const dns::Record* rec = nullptr;
  std::string owner;
  std::string zone;
  std::vector<std::uint8_t> owner_hash;
  std::uint8_t hash_algorithm = 0;
  std::uint8_t flags = 0;
  std::uint16_t iterations = 0;
  std::vector<std::uint8_t> salt;
  std::vector<std::uint8_t> next_hash;
  std::vector<std::uint16_t> types;

  [[nodiscard]] bool opt_out() const noexcept { return (flags & 0x01) != 0; }
};

constexpr std::string_view kBase32HexAlphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

std::optional<std::vector<std::uint8_t>> base32hex_decode(std::string_view in) {
  std::vector<std::uint8_t> out;
  std::uint32_t acc = 0;
  int bits = 0;
  for (char raw : in) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    if (c == '=') continue;
    const auto pos = kBase32HexAlphabet.find(c);
    if (pos == std::string_view::npos) return std::nullopt;
    acc = (acc << 5) | static_cast<std::uint32_t>(pos);
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xff));
    }
  }
  if (bits > 0) out.push_back(static_cast<std::uint8_t>((acc << (8 - bits)) & 0xff));
  return out;
}

std::optional<Nsec3Record> parse_nsec3(const dns::Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(dns::Type::NSEC3) || rec.rdata.size() < 5) {
    return std::nullopt;
  }
  Nsec3Record out;
  out.rec = &rec;
  out.owner = rec.name;
  const std::string_view owner_view(rec.name);
  const auto dot = owner_view.find('.');
  if (dot == std::string_view::npos) return std::nullopt;
  auto hash = base32hex_decode(owner_view.substr(0, dot));
  if (!hash) return std::nullopt;
  out.owner_hash = std::move(*hash);
  out.zone = std::string(owner_view.substr(dot + 1));

  const auto& rd = rec.rdata;
  std::size_t off = 0;
  out.hash_algorithm = rd[off++];
  out.flags = rd[off++];
  out.iterations = static_cast<std::uint16_t>((rd[off] << 8) | rd[off + 1]);
  off += 2;
  const std::size_t salt_len = rd[off++];
  if (off + salt_len > rd.size()) return std::nullopt;
  out.salt.assign(rd.begin() + static_cast<std::ptrdiff_t>(off),
                  rd.begin() + static_cast<std::ptrdiff_t>(off + salt_len));
  off += salt_len;
  if (off >= rd.size()) return std::nullopt;
  const std::size_t hash_len = rd[off++];
  if (off + hash_len > rd.size()) return std::nullopt;
  out.next_hash.assign(rd.begin() + static_cast<std::ptrdiff_t>(off),
                       rd.begin() + static_cast<std::ptrdiff_t>(off + hash_len));
  off += hash_len;
  out.types =
      parse_type_bitmap(std::span<const std::uint8_t>(rd).subspan(std::min(off, rd.size())));
  return out;
}

bool type_listed(const std::vector<std::uint16_t>& types, std::uint16_t type) {
  return std::find(types.begin(), types.end(), type) != types.end();
}

std::string ancestor_at(std::string_view name, std::size_t drop) {
  const auto labels = labels_of(name);
  std::string out;
  for (std::size_t i = drop; i < labels.size(); ++i) {
    if (!out.empty()) out.push_back('.');
    out += labels[i];
  }
  return out;
}

std::string wildcard_of(std::string_view name) {
  if (name.empty() || name == ".") return "*";
  return "*." + std::string(name);
}

struct NsecDenial {
  std::vector<NsecRecord> nsecs;

  [[nodiscard]] const NsecRecord* matching(std::string_view name) const {
    for (const auto& n : nsecs) {
      if (canonical_name_cmp(n.owner, name) == 0) return &n;
    }
    return nullptr;
  }
  [[nodiscard]] const NsecRecord* covering(std::string_view name) const {
    for (const auto& n : nsecs) {
      if (canonical_name_cmp(n.owner, n.next) < 0) {
        if (canonical_name_cmp(n.owner, name) < 0 && canonical_name_cmp(name, n.next) < 0) {
          return &n;
        }
      } else if (canonical_name_cmp(n.owner, name) < 0 || canonical_name_cmp(name, n.next) < 0) {
        return &n;
      }
    }
    return nullptr;
  }
  [[nodiscard]] std::optional<std::string> closest_encloser(std::string_view name) const {
    const auto labels = labels_of(name);
    for (std::size_t drop = 1; drop < labels.size(); ++drop) {
      auto candidate = ancestor_at(name, drop);
      if (matching(candidate) != nullptr) return candidate;
    }
    return std::nullopt;
  }
};

struct Nsec3Denial {
  std::vector<Nsec3Record> records;
  std::uint16_t iterations = 0;
  std::vector<std::uint8_t> salt;

  [[nodiscard]] std::optional<std::vector<std::uint8_t>> hash(std::string_view name) const {
    return nsec3_hashed_name(name, iterations, salt);
  }
  [[nodiscard]] const Nsec3Record* matching(std::string_view name) const {
    auto h = hash(name);
    if (!h) return nullptr;
    for (const auto& r : records) {
      if (r.owner_hash == *h) return &r;
    }
    return nullptr;
  }
  [[nodiscard]] const Nsec3Record* covering(std::string_view name) const {
    auto h = hash(name);
    if (!h) return nullptr;
    for (const auto& r : records) {
      if (r.owner_hash < r.next_hash) {
        if (r.owner_hash < *h && *h < r.next_hash) return &r;
      } else if (*h > r.owner_hash || *h < r.next_hash) {
        return &r;
      }
    }
    return nullptr;
  }
  [[nodiscard]] std::optional<std::string> closest_encloser(std::string_view name) const {
    const auto labels = labels_of(name);
    for (std::size_t drop = 1; drop < labels.size(); ++drop) {
      auto candidate = ancestor_at(name, drop);
      if (matching(candidate) != nullptr) return candidate;
    }
    return std::nullopt;
  }
};

std::string next_closer_of(std::string_view name, std::string_view ce) {
  const auto n = labels_of(name);
  const auto c = labels_of(ce);
  if (c.size() >= n.size()) return std::string(name);
  return ancestor_at(name, n.size() - c.size() - 1);
}

}

std::string_view validation_name(Validation v) noexcept {
  switch (v) {
    case Validation::secure:
      return "secure";
    case Validation::insecure:
      return "insecure";
    case Validation::bogus:
      return "bogus";
    case Validation::indeterminate:
      return "indeterminate";
  }
  return "indeterminate";
}

std::optional<Dnskey> parse_dnskey(const dns::Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(dns::Type::DNSKEY) || rec.rdata.size() < 4) {
    return std::nullopt;
  }
  Dnskey out;
  out.owner = rec.name;
  out.flags = static_cast<std::uint16_t>((rec.rdata[0] << 8) | rec.rdata[1]);
  out.protocol = rec.rdata[2];
  out.algorithm = rec.rdata[3];
  out.key.assign(rec.rdata.begin() + 4, rec.rdata.end());
  out.rdata = rec.rdata;
  return out;
}

std::optional<Rrsig> parse_rrsig(const dns::Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(dns::Type::RRSIG) || rec.rdata.size() < 19) {
    return std::nullopt;
  }
  Rrsig out;
  out.owner = rec.name;
  const auto rd = [&](std::size_t off) { return rec.rdata[off]; };
  out.type_covered = static_cast<std::uint16_t>((rd(0) << 8) | rd(1));
  out.algorithm = rd(2);
  out.labels = rd(3);
  const auto be32 = [&](std::size_t off) {
    return (static_cast<std::uint32_t>(rd(off)) << 24) |
           (static_cast<std::uint32_t>(rd(off + 1)) << 16) |
           (static_cast<std::uint32_t>(rd(off + 2)) << 8) | static_cast<std::uint32_t>(rd(off + 3));
  };
  out.original_ttl = be32(4);
  out.expiration = be32(8);
  out.inception = be32(12);
  out.key_tag = static_cast<std::uint16_t>((rd(16) << 8) | rd(17));

  std::size_t off = 18;
  std::string signer;
  while (off < rec.rdata.size()) {
    const std::uint8_t len = rec.rdata[off++];
    if (len == 0) break;
    if ((len & 0xC0) != 0 || off + len > rec.rdata.size()) return std::nullopt;
    if (!signer.empty()) signer.push_back('.');
    signer.append(reinterpret_cast<const char*>(rec.rdata.data() + off), len);
    off += len;
  }
  if (off > rec.rdata.size()) return std::nullopt;
  out.signer = signer;
  out.rdata_prefix.assign(rec.rdata.begin(), rec.rdata.begin() + static_cast<std::ptrdiff_t>(off));
  {
    std::size_t name_off = 18;
    (void)lower_name_at(out.rdata_prefix, name_off);
  }
  out.signature.assign(rec.rdata.begin() + static_cast<std::ptrdiff_t>(off), rec.rdata.end());
  return out;
}

std::optional<Ds> parse_ds(const dns::Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(dns::Type::DS) || rec.rdata.size() < 4) {
    return std::nullopt;
  }
  Ds out;
  out.owner = rec.name;
  out.key_tag = static_cast<std::uint16_t>((rec.rdata[0] << 8) | rec.rdata[1]);
  out.algorithm = rec.rdata[2];
  out.digest_type = rec.rdata[3];
  out.digest.assign(rec.rdata.begin() + 4, rec.rdata.end());
  return out;
}

std::uint16_t Dnskey::key_tag() const { return dnskey_key_tag(rdata); }

std::uint16_t dnskey_key_tag(const std::vector<std::uint8_t>& rdata) {
  std::uint32_t ac = 0;
  for (std::size_t i = 0; i < rdata.size(); ++i) {
    ac += (i % 2 == 0) ? (static_cast<std::uint32_t>(rdata[i]) << 8) : rdata[i];
  }
  ac += (ac >> 16) & 0xffff;
  return static_cast<std::uint16_t>(ac & 0xffff);
}

std::optional<std::vector<std::uint8_t>> ds_digest(std::uint8_t digest_type, std::string_view owner,
                                                   const std::vector<std::uint8_t>& key_rdata) {
  const EVP_MD* md = nullptr;
  switch (digest_type) {
    case 1:
      md = EVP_sha1();
      break;
    case 2:
      md = EVP_sha256();
      break;
    case 4:
      md = EVP_sha384();
      break;
    default:
      return std::nullopt;
  }
  std::vector<std::uint8_t> data = canonical_owner_wire(owner);
  data.insert(data.end(), key_rdata.begin(), key_rdata.end());
  std::vector<std::uint8_t> digest(EVP_MAX_MD_SIZE);
  unsigned int len = 0;
  if (EVP_Digest(data.data(), data.size(), digest.data(), &len, md, nullptr) != 1) {
    return std::nullopt;
  }
  digest.resize(len);
  return digest;
}

std::optional<std::vector<std::uint8_t>> canonical_rrset_data(const std::vector<dns::Record>& rrset,
                                                              const Rrsig& rrsig) {
  if (rrset.empty()) return std::nullopt;

  const std::string owner = strip_dot(rrset.front().name);
  const std::vector<std::string> labels = labels_of(owner);
  std::string signed_owner = owner;
  if (rrsig.labels < labels.size()) {
    signed_owner = "*.";
    for (std::size_t i = labels.size() - rrsig.labels; i < labels.size(); ++i) {
      signed_owner += labels[i];
      if (i + 1 < labels.size()) signed_owner.push_back('.');
    }
  } else if (rrsig.labels != labels.size()) {
    return std::nullopt;
  }
  const std::vector<std::uint8_t> owner_wire = canonical_owner_wire(signed_owner);

  struct Canon {
    std::vector<std::uint8_t> rdata;
    std::vector<std::uint8_t> chunk;
  };
  std::vector<Canon> canons;
  canons.reserve(rrset.size());
  for (const auto& rec : rrset) {
    if (rec.type != rrsig.type_covered || !name_eq(rec.name, rrset.front().name)) {
      return std::nullopt;
    }
    Canon c;
    c.rdata = canonical_rdata(rec);
    c.chunk = owner_wire;
    put_be16(c.chunk, rec.type);
    put_be16(c.chunk, rec.cls);
    put_be32(c.chunk, rrsig.original_ttl);
    put_be16(c.chunk, static_cast<std::uint16_t>(c.rdata.size()));
    c.chunk.insert(c.chunk.end(), c.rdata.begin(), c.rdata.end());
    canons.push_back(std::move(c));
  }
  std::sort(canons.begin(), canons.end(),
            [](const Canon& a, const Canon& b) { return a.rdata < b.rdata; });

  std::vector<std::uint8_t> out = rrsig.rdata_prefix;
  for (const auto& c : canons) out.insert(out.end(), c.chunk.begin(), c.chunk.end());
  return out;
}

Result<> verify_rrset(const std::vector<dns::Record>& rrset, const Rrsig& rrsig, const Dnskey& key,
                      std::chrono::system_clock::time_point now) {
  if (!supported_algorithm(rrsig.algorithm)) {
    return std::unexpected("dnssec: unsupported signature algorithm");
  }
  if (key.algorithm != rrsig.algorithm || key.key_tag() != rrsig.key_tag) {
    return std::unexpected("dnssec: key does not match signature");
  }
  if (key.protocol != 3) return std::unexpected("dnssec: unsupported key protocol");
  if (key.revoked()) return std::unexpected("dnssec: key is revoked");

  const std::uint32_t now_s = static_cast<std::uint32_t>(
      std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count());
  if (now_s < rrsig.inception) return std::unexpected("dnssec: signature not yet valid");
  if (now_s > rrsig.expiration) return std::unexpected("dnssec: signature expired");

  auto signed_data = canonical_rrset_data(rrset, rrsig);
  if (!signed_data) return std::unexpected("dnssec: malformed RRset for validation");

  auto pkey = pkey_from_dnskey(key);
  if (!pkey) return std::unexpected(pkey.error());

  std::vector<std::uint8_t> sig = rrsig.signature;
  if (rrsig.algorithm == 13 || rrsig.algorithm == 14) {
    auto der = ecdsa_sig_to_der(rrsig.algorithm, sig);
    if (!der) return std::unexpected(der.error());
    sig = std::move(*der);
  }

  EvpMdCtx ctx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
  if (!ctx) return std::unexpected("dnssec: creating verification context");
  const EVP_MD* md = digest_for_algorithm(rrsig.algorithm);
  if (EVP_DigestVerifyInit(ctx.get(), nullptr, md, nullptr, pkey->get()) != 1) {
    return std::unexpected("dnssec: initializing verification");
  }
  const int ok =
      EVP_DigestVerify(ctx.get(), sig.data(), sig.size(), signed_data->data(), signed_data->size());
  if (ok == 1) return {};
  if (ok == 0) return std::unexpected("dnssec: signature verification failed");
  return std::unexpected("dnssec: verification error");
}

namespace {

constexpr int kMaxFetches = 64;
constexpr int kMaxVerifications = 128;
constexpr std::uint16_t kMaxNsec3Iterations = 150;
thread_local int verifications_left = kMaxVerifications;

struct VerificationBudget {
  int saved = verifications_left;
  VerificationBudget() { verifications_left = kMaxVerifications; }
  ~VerificationBudget() { verifications_left = saved; }
  VerificationBudget(const VerificationBudget&) = delete;
  VerificationBudget& operator=(const VerificationBudget&) = delete;
};

bool spend_verification() {
  if (verifications_left <= 0) return false;
  --verifications_left;
  return true;
}

}

Validation validate_response(const dns::Message& response,
                             const std::vector<dns::Record>& ds_anchors,
                             std::chrono::system_clock::time_point now) {
  VerificationBudget budget;
  std::vector<dns::Record> all;
  all.insert(all.end(), response.answers.begin(), response.answers.end());
  all.insert(all.end(), response.authorities.begin(), response.authorities.end());
  all.insert(all.end(), response.additionals.begin(), response.additionals.end());

  std::vector<Rrsig> rrsigs;
  std::vector<Dnskey> keys;
  for (const auto& rec : all) {
    if (auto sig = parse_rrsig(rec); sig) rrsigs.push_back(std::move(*sig));
    if (auto key = parse_dnskey(rec); key) keys.push_back(std::move(*key));
  }
  if (rrsigs.empty()) return Validation::insecure;

  std::vector<Ds> anchors;
  for (const auto& rec : ds_anchors) {
    if (auto ds = parse_ds(rec); ds) anchors.push_back(std::move(*ds));
  }

  std::map<std::pair<std::string, std::uint16_t>, std::vector<const Rrsig*>> groups;
  for (const auto& sig : rrsigs) {
    groups[{lower_of(strip_dot(sig.owner)), sig.type_covered}].push_back(&sig);
  }

  bool saw_indeterminate = false;
  for (const auto& [set_key, sigs] : groups) {
    std::vector<dns::Record> rrset;
    for (const auto& rec : all) {
      if (rec.type == set_key.second && lower_of(strip_dot(rec.name)) == set_key.first) {
        rrset.push_back(rec);
      }
    }
    if (rrset.empty()) return Validation::bogus;

    bool verified = false;
    bool saw_candidate = false;
    for (const Rrsig* sig : sigs) {
      for (const auto& key : keys) {
        if (key.protocol != 3 || key.algorithm != sig->algorithm || key.key_tag() != sig->key_tag ||
            !name_eq(key.owner, sig->signer)) {
          continue;
        }
        saw_candidate = true;
        if (!spend_verification()) return Validation::indeterminate;
        if (!verify_rrset(rrset, *sig, key, now)) continue;
        if (!anchors.empty()) {
          const bool anchored = std::any_of(anchors.begin(), anchors.end(),
                                            [&key](const Ds& ds) { return ds_matches(ds, key); });
          if (!anchored) continue;
        }
        verified = true;
        break;
      }
      if (verified) break;
    }
    if (!verified) {
      if (!saw_candidate) {
        saw_indeterminate = true;
        continue;
      }
      return Validation::bogus;
    }
  }
  return saw_indeterminate ? Validation::indeterminate : Validation::secure;
}

int canonical_name_cmp(std::string_view a, std::string_view b) {
  const auto la = labels_of(a);
  const auto lb = labels_of(b);
  const std::size_t common = std::min(la.size(), lb.size());
  for (std::size_t i = 0; i < common; ++i) {
    const std::string& x = la[la.size() - 1 - i];
    const std::string& y = lb[lb.size() - 1 - i];
    const std::size_t n = std::min(x.size(), y.size());
    for (std::size_t j = 0; j < n; ++j) {
      const auto cx = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(x[j])));
      const auto cy = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(y[j])));
      if (cx != cy) return cx < cy ? -1 : 1;
    }
    if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
  }
  if (la.size() == lb.size()) return 0;
  return la.size() < lb.size() ? -1 : 1;
}

std::vector<std::uint16_t> parse_type_bitmap(std::span<const std::uint8_t> bitmap) {
  std::vector<std::uint16_t> out;
  std::size_t off = 0;
  while (off + 2 <= bitmap.size()) {
    const std::uint8_t window = bitmap[off++];
    const std::uint8_t len = bitmap[off++];
    if (off + len > bitmap.size()) break;
    for (std::size_t i = 0; i < len; ++i) {
      const std::uint8_t byte = bitmap[off + i];
      for (int bit = 0; bit < 8; ++bit) {
        if ((byte & (0x80U >> bit)) != 0) {
          out.push_back(
              static_cast<std::uint16_t>(window * 256 + i * 8 + static_cast<std::size_t>(bit)));
        }
      }
    }
    off += len;
  }
  return out;
}

std::optional<std::vector<std::uint8_t>> nsec3_hashed_name(std::string_view name,
                                                           std::uint16_t iterations,
                                                           std::span<const std::uint8_t> salt,
                                                           std::uint8_t hash_algorithm) {
  if (hash_algorithm != 1) return std::nullopt;
  std::vector<std::uint8_t> data = dns::encode_name(lower_of(name));
  data.insert(data.end(), salt.begin(), salt.end());

  std::vector<std::uint8_t> hash(EVP_MAX_MD_SIZE);
  unsigned int len = 0;
  if (EVP_Digest(data.data(), data.size(), hash.data(), &len, EVP_sha1(), nullptr) != 1) {
    return std::nullopt;
  }
  hash.resize(len);
  for (std::uint16_t i = 0; i < iterations; ++i) {
    std::vector<std::uint8_t> next = hash;
    next.insert(next.end(), salt.begin(), salt.end());
    if (EVP_Digest(next.data(), next.size(), hash.data(), &len, EVP_sha1(), nullptr) != 1) {
      return std::nullopt;
    }
    hash.resize(len);
  }
  return hash;
}

namespace {

Validation evaluate_denial_proof(const dns::Message& response) {
  if (response.questions.empty()) return Validation::insecure;
  const auto& question = response.questions.front();
  const std::string qname = question.name;
  const std::uint16_t qtype = question.type;
  const bool nxdomain = response.rcode() == 3;
  const bool nodata = response.rcode() == 0 && response.answers.empty();
  if (!nxdomain && !nodata) return Validation::insecure;

  std::vector<const dns::Record*> all;
  for (const auto& r : response.authorities) all.push_back(&r);
  for (const auto& r : response.additionals) all.push_back(&r);

  NsecDenial nsec_denial;
  Nsec3Denial nsec3_denial;
  bool have_nsec3_params = false;
  for (const auto* rec : all) {
    if (auto n = parse_nsec(*rec); n) {
      nsec_denial.nsecs.push_back(std::move(*n));
    } else if (auto n3 = parse_nsec3(*rec); n3) {
      if (n3->hash_algorithm != 1) return Validation::insecure;
      if (n3->iterations > kMaxNsec3Iterations) return Validation::insecure;
      if (!have_nsec3_params) {
        nsec3_denial.iterations = n3->iterations;
        nsec3_denial.salt = n3->salt;
        have_nsec3_params = true;
      } else if (n3->iterations != nsec3_denial.iterations || n3->salt != nsec3_denial.salt) {
        return Validation::bogus;
      }
      nsec3_denial.records.push_back(std::move(*n3));
    }
  }
  const bool use_nsec3 = !nsec3_denial.records.empty();
  if (!use_nsec3 && nsec_denial.nsecs.empty()) return Validation::bogus;

  constexpr std::uint16_t kTypeCname = 5;
  constexpr std::uint16_t kTypeSoa = 6;
  constexpr std::uint16_t kTypeNs = 2;
  constexpr std::uint16_t kTypeDs = 43;

  const auto is_delegation = [](const std::vector<std::uint16_t>& types) {
    return type_listed(types, kTypeNs) && !type_listed(types, kTypeSoa) &&
           !type_listed(types, kTypeDs);
  };

  if (!use_nsec3) {
    if (nxdomain) {
      if (nsec_denial.matching(qname) != nullptr) return Validation::bogus;
      auto ce = nsec_denial.closest_encloser(qname);
      if (!ce) return Validation::bogus;
      if (const auto* cem = nsec_denial.matching(*ce);
          cem != nullptr && is_delegation(cem->types)) {
        return Validation::insecure;
      }
      if (!nsec_denial.covering(qname)) return Validation::bogus;
      if (!nsec_denial.covering(wildcard_of(*ce))) return Validation::bogus;
      return Validation::secure;
    }
    if (const auto* m = nsec_denial.matching(qname); m != nullptr) {
      if (type_listed(m->types, qtype) || type_listed(m->types, kTypeCname)) {
        return Validation::bogus;
      }
      if (is_delegation(m->types)) return Validation::insecure;
      return Validation::secure;
    }
    auto ce = nsec_denial.closest_encloser(qname);
    if (!ce) return Validation::bogus;
    if (const auto* cem = nsec_denial.matching(*ce); cem != nullptr && is_delegation(cem->types)) {
      return Validation::insecure;
    }
    if (!nsec_denial.covering(qname)) return Validation::bogus;
    const auto* w = nsec_denial.matching(wildcard_of(*ce));
    if (w == nullptr || type_listed(w->types, qtype) || type_listed(w->types, kTypeCname)) {
      return Validation::bogus;
    }
    return Validation::secure;
  }

  if (nxdomain) {
    if (nsec3_denial.matching(qname) != nullptr) return Validation::bogus;
    auto ce = nsec3_denial.closest_encloser(qname);
    if (!ce) return Validation::bogus;
    if (const auto* cem = nsec3_denial.matching(*ce); cem != nullptr && is_delegation(cem->types)) {
      return Validation::insecure;
    }
    const auto next_closer = next_closer_of(qname, *ce);
    const auto* cov = nsec3_denial.covering(next_closer);
    if (cov == nullptr) return Validation::bogus;
    if (cov->opt_out()) return Validation::insecure;
    if (!nsec3_denial.covering(wildcard_of(*ce))) return Validation::bogus;
    return Validation::secure;
  }
  if (const auto* m = nsec3_denial.matching(qname); m != nullptr) {
    if (type_listed(m->types, qtype) || type_listed(m->types, kTypeCname)) {
      return Validation::bogus;
    }
    if (is_delegation(m->types)) return Validation::insecure;
    return Validation::secure;
  }
  auto ce = nsec3_denial.closest_encloser(qname);
  if (!ce) return Validation::bogus;
  if (const auto* cem = nsec3_denial.matching(*ce); cem != nullptr && is_delegation(cem->types)) {
    return Validation::insecure;
  }
  const auto* cov = nsec3_denial.covering(qname);
  if (cov == nullptr) return Validation::bogus;
  if (cov->opt_out()) return Validation::insecure;
  const auto* w = nsec3_denial.matching(wildcard_of(*ce));
  if (w == nullptr || type_listed(w->types, qtype) || type_listed(w->types, kTypeCname)) {
    return Validation::bogus;
  }
  return Validation::secure;
}

}

Validation validate_denial(const dns::Message& response, const std::vector<dns::Record>& ds_anchors,
                           std::chrono::system_clock::time_point now) {
  if (response.questions.empty()) return Validation::insecure;
  const bool nxdomain = response.rcode() == 3;
  const bool nodata = response.rcode() == 0 && response.answers.empty();
  if (!nxdomain && !nodata) return Validation::insecure;

  const auto base = validate_response(response, ds_anchors, now);
  if (base != Validation::secure) return base;

  return evaluate_denial_proof(response);
}

namespace {

std::vector<std::string> split_spaces(std::string_view s) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    const std::size_t start = i;
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i > start) out.emplace_back(s.substr(start, i - start));
  }
  return out;
}

std::vector<std::uint8_t> base64_decode(std::string_view in) {
  constexpr std::string_view alphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<std::uint8_t> out;
  std::uint32_t acc = 0;
  int bits = 0;
  for (char c : in) {
    if (c == '=' || std::isspace(static_cast<unsigned char>(c))) continue;
    const auto pos = alphabet.find(c);
    if (pos == std::string_view::npos) return {};
    acc = (acc << 6) | static_cast<std::uint32_t>(pos);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xff));
    }
  }
  return out;
}

std::vector<std::uint8_t> hex_decode(std::string_view in) {
  std::vector<std::uint8_t> out;
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (std::size_t i = 0; i + 1 < in.size(); i += 2) {
    const int hi = nibble(in[i]);
    const int lo = nibble(in[i + 1]);
    if (hi < 0 || lo < 0) return {};
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return out;
}

}

Result<TrustAnchor> parse_trust_anchor(std::string_view line) {
  TrustAnchor out;
  const auto fields = split_spaces(line);
  if (fields.empty() || fields[0].starts_with('#') || fields[0].starts_with(';')) {
    return out;
  }
  const std::string& kind = fields[0];
  if (kind == "DS") {
    if (fields.size() != 6) return std::unexpected("trust anchor: DS needs 6 fields");
    Ds ds;
    ds.owner = fields[1];
    try {
      ds.key_tag = static_cast<std::uint16_t>(std::stoul(fields[2]));
      ds.algorithm = static_cast<std::uint8_t>(std::stoul(fields[3]));
      ds.digest_type = static_cast<std::uint8_t>(std::stoul(fields[4]));
    } catch (const std::exception&) {
      return std::unexpected("trust anchor: invalid DS number");
    }
    ds.digest = hex_decode(fields[5]);
    if (ds.digest.empty()) return std::unexpected("trust anchor: invalid DS digest");
    out.ds = std::move(ds);
    return out;
  }
  if (kind == "DNSKEY") {
    if (fields.size() != 6) return std::unexpected("trust anchor: DNSKEY needs 6 fields");
    Dnskey key;
    key.owner = fields[1];
    try {
      key.flags = static_cast<std::uint16_t>(std::stoul(fields[2]));
      key.protocol = static_cast<std::uint8_t>(std::stoul(fields[3]));
      key.algorithm = static_cast<std::uint8_t>(std::stoul(fields[4]));
    } catch (const std::exception&) {
      return std::unexpected("trust anchor: invalid DNSKEY number");
    }
    key.key = base64_decode(fields[5]);
    if (key.key.empty()) return std::unexpected("trust anchor: invalid DNSKEY key");
    key.rdata.push_back(static_cast<std::uint8_t>(key.flags >> 8));
    key.rdata.push_back(static_cast<std::uint8_t>(key.flags & 0xff));
    key.rdata.push_back(key.protocol);
    key.rdata.push_back(key.algorithm);
    key.rdata.insert(key.rdata.end(), key.key.begin(), key.key.end());
    out.dnskey = std::move(key);
    return out;
  }
  return std::unexpected(std::format("trust anchor: unknown kind \"{}\"", kind));
}

namespace {

bool is_under(std::string_view child, std::string_view parent) {
  if (parent.empty()) return true;
  if (child == parent) return true;
  return child.size() > parent.size() && child.ends_with(parent) &&
         child[child.size() - parent.size() - 1] == '.';
}

std::size_t label_count(std::string_view name) {
  if (name.empty()) return 0;
  return static_cast<std::size_t>(std::count(name.begin(), name.end(), '.')) + 1;
}

std::string parent_zone(std::string_view name) {
  const auto dot = name.find('.');
  if (dot == std::string_view::npos) return {};
  return std::string(name.substr(dot + 1));
}

}

Validation validate_chain(const dns::Message& response, const std::vector<TrustAnchor>& anchors,
                          std::chrono::system_clock::time_point now) {
  VerificationBudget budget;
  std::vector<dns::Record> all;
  all.insert(all.end(), response.answers.begin(), response.answers.end());
  all.insert(all.end(), response.authorities.begin(), response.authorities.end());
  all.insert(all.end(), response.additionals.begin(), response.additionals.end());

  std::map<std::string, std::vector<Dnskey>> keys;
  std::vector<Rrsig> rrsigs;
  for (const auto& rec : all) {
    if (auto k = parse_dnskey(rec); k) keys[lower_of(strip_dot(k->owner))].push_back(std::move(*k));
    if (auto s = parse_rrsig(rec); s) rrsigs.push_back(std::move(*s));
  }

  std::map<std::string, std::vector<Dnskey>> trusted;

  auto has_key = [](const std::vector<Dnskey>& list, const Dnskey& candidate) {
    return std::any_of(list.begin(), list.end(),
                       [&candidate](const Dnskey& k) { return k.rdata == candidate.rdata; });
  };

  const auto bind_zone_keys = [&](const std::string& zone,
                                  const std::vector<Dnskey>& matched) -> bool {
    if (matched.empty()) return true;
    auto& target = trusted[zone];
    const auto& zone_keys = keys[zone];
    std::vector<dns::Record> dnskey_rrset;
    for (const auto& rec : all) {
      if (rec.type == static_cast<std::uint16_t>(dns::Type::DNSKEY) &&
          lower_of(strip_dot(rec.name)) == zone) {
        dnskey_rrset.push_back(rec);
      }
    }
    bool rrset_signed = false;
    for (const auto& sig : rrsigs) {
      if (sig.type_covered != static_cast<std::uint16_t>(dns::Type::DNSKEY) ||
          lower_of(strip_dot(sig.owner)) != zone || lower_of(strip_dot(sig.signer)) != zone) {
        continue;
      }
      for (const auto& pk : matched) {
        if (pk.algorithm != sig.algorithm || pk.key_tag() != sig.key_tag) continue;
        if (!spend_verification()) return false;
        if (dnskey_rrset.empty() || !verify_rrset(dnskey_rrset, sig, pk, now)) continue;
        rrset_signed = true;
        break;
      }
      if (rrset_signed) break;
    }
    if (rrset_signed) {
      for (const auto& k : zone_keys) {
        if (!has_key(target, k)) target.push_back(k);
      }
      return true;
    }
    for (const auto& k : matched) {
      if (!has_key(target, k)) target.push_back(k);
    }
    return true;
  };

  for (const auto& anchor : anchors) {
    std::string zone;
    std::vector<Dnskey> matched;
    if (anchor.dnskey) {
      zone = lower_of(strip_dot(anchor.dnskey->owner));
      for (const auto& k : keys[zone]) {
        if (k.rdata == anchor.dnskey->rdata) matched.push_back(k);
      }
    } else if (anchor.ds) {
      zone = lower_of(strip_dot(anchor.ds->owner));
      for (const auto& k : keys[zone]) {
        if (ds_matches(*anchor.ds, k)) matched.push_back(k);
      }
    } else {
      continue;
    }
    if (!bind_zone_keys(zone, matched)) return Validation::indeterminate;
  }

  const auto find_rrset = [&all](std::string_view zone, std::uint16_t type) {
    std::vector<dns::Record> out;
    for (const auto& rec : all) {
      if (rec.type == type && lower_of(strip_dot(rec.name)) == zone) out.push_back(rec);
    }
    return out;
  };

  bool changed = true;
  while (changed) {
    changed = false;
    std::map<std::string, std::vector<Dnskey>> pending;
    for (const auto& [zone, zone_keys] : keys) {
      if (trusted.contains(zone) || pending.contains(zone)) continue;
      const auto ds_records = find_rrset(zone, static_cast<std::uint16_t>(dns::Type::DS));
      if (ds_records.empty()) continue;
      std::vector<Ds> child_ds;
      for (const auto& r : ds_records) {
        if (auto d = parse_ds(r); d) child_ds.push_back(std::move(*d));
      }
      for (const auto& [parent, parent_keys] : trusted) {
        if (parent == zone || !is_under(zone, parent)) continue;
        bool ds_ok = false;
        for (const auto& sig : rrsigs) {
          if (sig.type_covered != static_cast<std::uint16_t>(dns::Type::DS) ||
              lower_of(strip_dot(sig.owner)) != zone || lower_of(strip_dot(sig.signer)) != parent) {
            continue;
          }
          for (const auto& pk : parent_keys) {
            if (pk.algorithm != sig.algorithm || pk.key_tag() != sig.key_tag) continue;
            if (!spend_verification()) return Validation::indeterminate;
            if (verify_rrset(ds_records, sig, pk, now)) {
              ds_ok = true;
              break;
            }
          }
          if (ds_ok) break;
        }
        if (!ds_ok) continue;
        for (const auto& d : child_ds) {
          for (const auto& k : zone_keys) {
            if (!ds_matches(d, k)) continue;
            if (has_key(pending[zone], k)) continue;
            pending[zone].push_back(k);
          }
        }
      }
    }
    for (const auto& [zone, matched] : pending) {
      const std::size_t before = trusted[zone].size();
      if (!bind_zone_keys(zone, matched)) return Validation::indeterminate;
      if (trusted[zone].size() != before) changed = true;
    }
  }

  bool saw_sig = false;
  bool saw_indeterminate = false;
  bool unsigned_under_trusted = false;
  const auto verify_section = [&](const std::vector<dns::Record>& section,
                                  bool reject_unsigned_in_trusted) -> std::optional<Validation> {
    std::map<std::pair<std::string, std::uint16_t>, std::vector<dns::Record>> groups;
    for (const auto& rec : section) {
      if (rec.type == static_cast<std::uint16_t>(dns::Type::RRSIG)) continue;
      groups[{lower_of(strip_dot(rec.name)), rec.type}].push_back(rec);
    }
    for (const auto& [key, rrset] : groups) {
      std::vector<const Rrsig*> sigs;
      for (const auto& sig : rrsigs) {
        if (sig.type_covered == key.second && lower_of(strip_dot(sig.owner)) == key.first) {
          sigs.push_back(&sig);
        }
      }
      if (sigs.empty()) {
        if (reject_unsigned_in_trusted) {
          for (const auto& [zone, zone_keys] : trusted) {
            (void)zone_keys;
            if (is_under(key.first, zone)) {
              unsigned_under_trusted = true;
              return Validation::bogus;
            }
          }
        }
        continue;
      }
      saw_sig = true;
      bool verified = false;
      bool saw_trusted_signer = false;
      for (const auto* sig : sigs) {
        const auto signer = lower_of(strip_dot(sig->signer));
        auto it = trusted.find(signer);
        if (it == trusted.end()) continue;
        saw_trusted_signer = true;
        for (const auto& k : it->second) {
          if (k.algorithm != sig->algorithm || k.key_tag() != sig->key_tag) continue;
          if (!spend_verification()) return Validation::indeterminate;
          if (!verify_rrset(rrset, *sig, k, now)) continue;
          verified = true;
          break;
        }
        if (verified) break;
      }
      if (!verified) {
        if (saw_trusted_signer) return Validation::bogus;
        saw_indeterminate = true;
        continue;
      }
    }
    return std::nullopt;
  };

  if (auto v = verify_section(response.answers, true)) return *v;
  if (auto v = verify_section(response.authorities, false)) return *v;
  if (!saw_sig) {
    for (const auto& rec : response.answers) {
      const auto name = lower_of(strip_dot(rec.name));
      for (const auto& [zone, zone_keys] : trusted) {
        (void)zone_keys;
        if (is_under(name, zone)) return Validation::bogus;
      }
    }
    return Validation::insecure;
  }
  if (saw_indeterminate) return Validation::indeterminate;

  const bool nxdomain = response.rcode() == 3;
  const bool nodata = response.rcode() == 0 && response.answers.empty();
  if (nxdomain || nodata) return evaluate_denial_proof(response);
  return Validation::secure;
}

Validation validate_live(const dns::Message& response, const std::vector<TrustAnchor>& anchors,
                         const RecordFetch& fetch, std::chrono::system_clock::time_point now) {
  VerificationBudget budget;
  if (anchors.empty()) return validate_response(response, {}, now);

  std::set<std::string> have_dnskey;
  std::set<std::string> have_ds;
  std::set<std::string> signers;
  for (const auto* section : {&response.answers, &response.authorities, &response.additionals}) {
    for (const auto& rec : *section) {
      const auto owner = lower_of(strip_dot(rec.name));
      if (rec.type == static_cast<std::uint16_t>(dns::Type::DNSKEY)) have_dnskey.insert(owner);
      if (rec.type == static_cast<std::uint16_t>(dns::Type::DS)) have_ds.insert(owner);
    }
  }
  for (const auto* section : {&response.answers, &response.authorities}) {
    for (const auto& rec : *section) {
      if (auto sig = parse_rrsig(rec); sig) signers.insert(lower_of(strip_dot(sig->signer)));
    }
  }
  std::set<std::string> unsigned_names;
  for (const auto& rec : response.answers) {
    if (rec.type == static_cast<std::uint16_t>(dns::Type::RRSIG)) continue;
    const auto name = lower_of(strip_dot(rec.name));
    bool covered = false;
    for (const auto& other : response.answers) {
      if (other.type != static_cast<std::uint16_t>(dns::Type::RRSIG)) continue;
      if (lower_of(strip_dot(other.name)) != name) continue;
      if (auto sig = parse_rrsig(other); sig && sig->type_covered == rec.type) {
        covered = true;
        break;
      }
    }
    if (!covered) unsigned_names.insert(name);
  }

  std::vector<std::string> anchor_zones;
  anchor_zones.reserve(anchors.size());
  for (const auto& anchor : anchors) {
    if (anchor.ds)
      anchor_zones.push_back(lower_of(strip_dot(anchor.ds->owner)));
    else if (anchor.dnskey)
      anchor_zones.push_back(lower_of(strip_dot(anchor.dnskey->owner)));
  }
  const auto closest_anchor = [&](std::string_view name) -> std::string {
    std::string top;
    bool anchored = false;
    for (const auto& zone : anchor_zones) {
      if (!is_under(name, zone)) continue;
      if (!anchored || label_count(zone) > label_count(top)) {
        top = zone;
        anchored = true;
      }
    }
    return anchored ? top : std::string();
  };

  dns::Message augmented = response;
  bool lookup_failed = false;
  std::map<std::pair<std::string, std::uint16_t>, std::vector<dns::Record>> fetched;
  const auto fetch_into = [&](const std::string& zone, std::uint16_t type,
                              std::set<std::string>& have) {
    if (have.contains(zone)) return;
    have.insert(zone);
    if (fetched.size() >= static_cast<std::size_t>(kMaxFetches)) {
      lookup_failed = true;
      return;
    }
    if (!fetch) {
      lookup_failed = true;
      return;
    }
    auto records = fetch(zone, type);
    if (!records) {
      lookup_failed = true;
      return;
    }
    fetched[{zone, type}] = *records;
    for (const auto& rec : *records) augmented.additionals.push_back(rec);
  };

  for (const auto& signer : signers) {
    const std::string top = closest_anchor(signer);
    if (top.empty()) continue;
    for (std::string zone = signer;; zone = parent_zone(zone)) {
      fetch_into(zone, static_cast<std::uint16_t>(dns::Type::DNSKEY), have_dnskey);
      if (zone == top) break;
      fetch_into(zone, static_cast<std::uint16_t>(dns::Type::DS), have_ds);
      if (zone.empty()) break;
    }
  }
  for (const auto& name : unsigned_names) {
    const std::string top = closest_anchor(name);
    if (top.empty()) continue;
    fetch_into(top, static_cast<std::uint16_t>(dns::Type::DNSKEY), have_dnskey);
    for (std::string zone = name; zone != top && !zone.empty(); zone = parent_zone(zone)) {
      fetch_into(zone, static_cast<std::uint16_t>(dns::Type::DS), have_ds);
    }
  }

  const Validation result = validate_chain(augmented, anchors, now);
  if (result != Validation::bogus || unsigned_names.empty()) {
    if (lookup_failed && result == Validation::indeterminate) return result;
    return result;
  }
  if (lookup_failed) return Validation::indeterminate;

  bool all_unsigned_delegations = true;
  for (const auto& name : unsigned_names) {
    const std::string top = closest_anchor(name);
    if (top.empty() || name == top) {
      all_unsigned_delegations = false;
      break;
    }
    auto it = fetched.find({name, static_cast<std::uint16_t>(dns::Type::DS)});
    if (it == fetched.end()) {
      all_unsigned_delegations = false;
      break;
    }
    bool has_ds_record = false;
    bool has_denial = false;
    for (const auto& rec : it->second) {
      if (rec.type == static_cast<std::uint16_t>(dns::Type::DS)) has_ds_record = true;
      if (rec.type == static_cast<std::uint16_t>(dns::Type::NSEC) ||
          rec.type == static_cast<std::uint16_t>(dns::Type::NSEC3) ||
          rec.type == static_cast<std::uint16_t>(dns::Type::RRSIG)) {
        has_denial = true;
      }
    }
    if (has_ds_record || !has_denial) {
      all_unsigned_delegations = false;
      break;
    }
    dns::Message proof;
    proof.header.qr = true;
    proof.questions.push_back(
        dns::Question{name, static_cast<std::uint16_t>(dns::Type::DS), dns::kClassIN});
    for (const auto& rec : it->second) proof.authorities.push_back(rec);
    for (const auto& rec : augmented.additionals) proof.additionals.push_back(rec);
    const Validation v = validate_chain(proof, anchors, now);
    if (v != Validation::secure && v != Validation::insecure) {
      all_unsigned_delegations = false;
      break;
    }
  }
  if (all_unsigned_delegations) return Validation::insecure;
  return Validation::bogus;
}

const std::vector<std::string>& builtin_root_anchors() {
  static const std::vector<std::string> kAnchors = {
      "DS . 20326 8 2 E06D44B80B8F1D39A95C0B0D7C65D08458E880409BBC683457104237C7F8EC8D",
      "DS . 38696 8 2 683D2D0ACB8C9B712A1948B27F741219298D0A450D612C483AF444A4C0FB2B16",
  };
  return kAnchors;
}

namespace {

constexpr std::uint16_t type_code(dns::Type type) { return static_cast<std::uint16_t>(type); }

std::string norm_name(std::string_view name) { return lower_of(strip_dot(name)); }

bool covers_name(const NsecRecord& n, std::string_view name) {
  const bool after_owner = canonical_name_cmp(n.owner, name) < 0;
  const bool before_next = canonical_name_cmp(name, n.next) < 0;
  if (canonical_name_cmp(n.owner, n.next) < 0) return after_owner && before_next;
  return after_owner || before_next;
}

std::string common_ancestor(std::string_view a, std::string_view b) {
  const std::string other = norm_name(b);
  for (std::string name = norm_name(a);; name = parent_zone(name)) {
    if (is_under(other, name)) return name;
  }
}

class TopDownValidator {
 public:
  TopDownValidator(const std::vector<TrustAnchor>& anchors, const RecordFetch& fetch,
                   std::chrono::system_clock::time_point now)
      : anchors_(anchors), fetch_(fetch), now_(now) {}

  Validation validate(const dns::Message& response) {
    if (response.questions.empty()) return Validation::indeterminate;
    const auto& question = response.questions.front();
    if (question.cls != dns::kClassIN) return Validation::insecure;
    const bool nxdomain = response.rcode() == 3;
    if (response.rcode() != 0 && !nxdomain) return Validation::insecure;

    bool checked = false;
    Validation result = Validation::secure;
    const auto merge = [&](Validation v) {
      checked = true;
      if (rank(v) > rank(result)) result = v;
    };

    std::set<std::pair<std::string, std::uint16_t>> seen;
    for (const auto& rec : response.answers) {
      if (rec.type == type_code(dns::Type::RRSIG)) continue;
      const auto owner = norm_name(rec.name);
      if (!seen.insert({owner, rec.type}).second) continue;
      if (synthesized_from_dname(rec, response.answers)) continue;
      merge(rrset_status(owner, rec.type, response));
      if (result == Validation::bogus) return result;
    }

    std::string name = norm_name(question.name);
    bool answered = false;
    for (int hops = 0; hops < 32; ++hops) {
      std::string next;
      for (const auto& rec : response.answers) {
        if (norm_name(rec.name) != name) continue;
        if (rec.type == question.type || question.type == type_code(dns::Type::ANY)) {
          answered = true;
        } else if (rec.type == type_code(dns::Type::CNAME)) {
          if (auto target = dns::record_name_target(rec); target) next = norm_name(*target);
        }
      }
      if (answered || next.empty()) break;
      name = std::move(next);
    }
    if (nxdomain || !answered) {
      merge(denial_status(name, question.type, nxdomain, response.authorities));
    }
    return checked ? result : Validation::insecure;
  }

 private:
  using Records = std::vector<dns::Record>;

  struct Zone {
    Validation status = Validation::indeterminate;
    std::string name;
    std::vector<Dnskey> keys;
  };

  struct Step {
    enum class Kind : std::uint8_t {
      no_cut,
      nonexistent,
      zone,
    };
    Kind kind = Kind::no_cut;
    Zone zone;
  };


  static int rank(Validation v) {
    switch (v) {
      case Validation::secure:
        return 0;
      case Validation::insecure:
        return 1;
      case Validation::indeterminate:
        return 2;
      case Validation::bogus:
        return 3;
    }
    return 3;
  }

  const std::optional<Records>& lookup(const std::string& name, dns::Type type) {
    const std::pair<std::string, std::uint16_t> key{name, type_code(type)};
    if (auto it = fetched_.find(key); it != fetched_.end()) return it->second;
    std::optional<Records> records;
    if (fetch_ && fetches_left_ > 0) {
      --fetches_left_;
      records = fetch_(name.empty() ? std::string_view(".") : std::string_view(name), key.second);
    }
    return fetched_.emplace(key, std::move(records)).first->second;
  }

  Validation verify(const Zone& zone, const Records& records, const std::string& owner,
                    std::uint16_t type, Rrsig* used = nullptr) {
    if (!is_under(owner, zone.name)) return Validation::bogus;
    Records rrset;
    for (const auto& rec : records) {
      if (rec.type == type && norm_name(rec.name) == owner) rrset.push_back(rec);
    }
    if (rrset.empty()) return Validation::bogus;
    for (const auto& rec : records) {
      const auto sig = parse_rrsig(rec);
      if (!sig || sig->type_covered != type || norm_name(sig->owner) != owner ||
          norm_name(sig->signer) != zone.name) {
        continue;
      }
      for (const auto& key : zone.keys) {
        if (key.algorithm != sig->algorithm || key.key_tag() != sig->key_tag) continue;
        if (verifications_left_ <= 0) return Validation::indeterminate;
        --verifications_left_;
        if (!verify_rrset(rrset, *sig, key, now_)) continue;
        if (used != nullptr) *used = *sig;
        return Validation::secure;
      }
    }
    return Validation::bogus;
  }

  template <typename Pred>
  Zone establish(const std::string& name, const Pred& is_entry_point) {
    Zone zone{Validation::indeterminate, name, {}};
    const auto& records = lookup(name, dns::Type::DNSKEY);
    if (!records) return zone;
    std::vector<Dnskey> keys;
    for (const auto& rec : *records) {
      auto key = parse_dnskey(rec);
      if (!key || norm_name(key->owner) != name) continue;
      if ((key->flags & 0x0100) == 0 || key->protocol != 3 || key->revoked()) continue;
      keys.push_back(std::move(*key));
    }
    zone.status = Validation::bogus;
    for (const auto& key : keys) {
      if (!is_entry_point(key)) continue;
      const Zone entry{Validation::secure, name, {key}};
      const auto v = verify(entry, *records, name, type_code(dns::Type::DNSKEY));
      if (v == Validation::bogus) continue;
      zone.status = v;
      if (v == Validation::secure) zone.keys = std::move(keys);
      return zone;
    }
    return zone;
  }

  Zone anchor_zone(const std::string& name) {
    return establish(name, [&](const Dnskey& key) {
      return std::ranges::any_of(anchors_, [&](const TrustAnchor& anchor) {
        if (anchor.ds) return ds_matches(*anchor.ds, key);
        return anchor.dnskey && norm_name(anchor.dnskey->owner) == name &&
               anchor.dnskey->rdata == key.rdata;
      });
    });
  }

  std::vector<NsecRecord> authentic_nsecs(const Zone& zone, const Records& records) {
    std::vector<NsecRecord> out;
    for (const auto& rec : records) {
      auto n = parse_nsec(rec);
      if (!n || verify(zone, records, norm_name(rec.name), rec.type) != Validation::secure) {
        continue;
      }
      out.push_back(std::move(*n));
    }
    return out;
  }

  Nsec3Denial authentic_nsec3s(const Zone& zone, const Records& records) {
    Nsec3Denial out;
    for (const auto& rec : records) {
      auto n = parse_nsec3(rec);
      if (!n || n->hash_algorithm != 1 || norm_name(n->zone) != zone.name) continue;
      if (verify(zone, records, norm_name(rec.name), rec.type) != Validation::secure) continue;
      if (out.records.empty()) {
        out.iterations = n->iterations;
        out.salt = n->salt;
      } else if (n->iterations != out.iterations || n->salt != out.salt) {
        continue;
      }
      out.records.push_back(std::move(*n));
    }
    return out;
  }

  static Step cut(Validation status, const std::string& name) {
    return Step{Step::Kind::zone, Zone{status, name, {}}};
  }

  static Step cut_from_types(const std::vector<std::uint16_t>& types, const std::string& name) {
    if (type_listed(types, type_code(dns::Type::DS))) return cut(Validation::bogus, name);
    if (type_listed(types, type_code(dns::Type::NS)) &&
        !type_listed(types, type_code(dns::Type::SOA))) {
      return cut(Validation::insecure, name);
    }
    return Step{};
  }

  Step descend(const Zone& parent, const std::string& child) {
    const auto& records = lookup(child, dns::Type::DS);
    if (!records) return cut(Validation::indeterminate, child);

    std::vector<Ds> ds_set;
    bool has_ds = false;
    bool has_cname = false;
    for (const auto& rec : *records) {
      const auto owner = norm_name(rec.name);
      if (rec.type == type_code(dns::Type::DNAME) && owner != child && is_under(child, owner) &&
          verify(parent, *records, owner, rec.type) == Validation::secure) {
        return Step{Step::Kind::nonexistent, {}};
      }
      if (owner != child) continue;
      if (rec.type == type_code(dns::Type::CNAME)) has_cname = true;
      if (rec.type != type_code(dns::Type::DS)) continue;
      has_ds = true;
      auto ds = parse_ds(rec);
      if (ds && supported_algorithm(ds->algorithm) &&
          (ds->digest_type == 1 || ds->digest_type == 2 || ds->digest_type == 4)) {
        ds_set.push_back(std::move(*ds));
      }
    }
    if (has_ds) {
      const auto v = verify(parent, *records, child, type_code(dns::Type::DS));
      if (v != Validation::secure) return cut(v, child);
      if (ds_set.empty()) return cut(Validation::insecure, child);
      if (std::ranges::any_of(ds_set, [](const Ds& ds) { return ds.digest_type != 1; })) {
        std::erase_if(ds_set, [](const Ds& ds) { return ds.digest_type == 1; });
      }
      return Step{Step::Kind::zone, establish(child, [&](const Dnskey& key) {
                    return std::ranges::any_of(ds_set,
                                               [&](const Ds& ds) { return ds_matches(ds, key); });
                  })};
    }
    if (has_cname &&
        verify(parent, *records, child, type_code(dns::Type::CNAME)) == Validation::secure) {
      return Step{};
    }

    const auto nsecs = authentic_nsecs(parent, *records);
    for (const auto& n : nsecs) {
      if (norm_name(n.owner) == child) return cut_from_types(n.types, child);
    }
    for (const auto& n : nsecs) {
      if (!covers_name(n, child)) continue;
      if (is_under(norm_name(n.next), child)) return Step{};
      return Step{Step::Kind::nonexistent, {}};
    }
    const auto nsec3 = authentic_nsec3s(parent, *records);
    if (!nsec3.records.empty()) {
      if (nsec3.iterations > kMaxNsec3Iterations) return cut(Validation::insecure, child);
      if (const auto* m = nsec3.matching(child); m != nullptr) {
        return cut_from_types(m->types, child);
      }
      if (const auto* c = nsec3.covering(child); c != nullptr) {
        if (c->opt_out()) return cut(Validation::insecure, child);
        return Step{Step::Kind::nonexistent, {}};
      }
    }
    return cut(verifications_left_ > 0 ? Validation::bogus : Validation::indeterminate, child);
  }

  Zone walk(const std::string& name, bool parent_side) {
    std::string top;
    bool anchored = false;
    for (const auto& anchor : anchors_) {
      if (!anchor.ds && !anchor.dnskey) continue;
      const auto zone = norm_name(anchor.ds ? anchor.ds->owner : anchor.dnskey->owner);
      if (!is_under(name, zone) || (parent_side && !name.empty() && zone == name)) continue;
      if (!anchored || label_count(zone) > label_count(top)) top = zone;
      anchored = true;
    }
    if (!anchored) return Zone{Validation::insecure, {}, {}};

    if (!anchor_zones_.contains(top)) anchor_zones_.emplace(top, anchor_zone(top));
    Zone zone = anchor_zones_.at(top);
    for (std::size_t drop = label_count(name) - label_count(top); drop-- > 0;) {
      if (zone.status != Validation::secure) return zone;
      if (parent_side && drop == 0) break;
      const auto child = ancestor_at(name, drop);
      auto it = steps_.find(child);
      if (it == steps_.end()) it = steps_.emplace(child, descend(zone, child)).first;
      if (it->second.kind == Step::Kind::nonexistent) break;
      if (it->second.kind == Step::Kind::zone) zone = it->second.zone;
    }
    return zone;
  }

  Validation rrset_status(const std::string& owner, std::uint16_t type,
                          const dns::Message& response) {
    const bool parent_side = type == type_code(dns::Type::DS) && !owner.empty();
    std::set<std::string> signers;
    for (const auto& rec : response.answers) {
      const auto sig = parse_rrsig(rec);
      if (!sig || sig->type_covered != type || norm_name(sig->owner) != owner) continue;
      auto signer = norm_name(sig->signer);
      if (is_under(owner, signer) && !(parent_side && signer == owner)) {
        signers.insert(std::move(signer));
      }
    }
    for (const auto& signer : signers) {
      const Zone zone = walk(signer, false);
      if (zone.status != Validation::secure || zone.name != signer) continue;
      Rrsig used;
      if (verify(zone, response.answers, owner, type, &used) != Validation::secure) continue;
      return expansion_status(zone, used, owner, response.authorities);
    }
    const Zone zone = walk(owner, parent_side);
    if (zone.status != Validation::secure) return zone.status;
    return verifications_left_ > 0 ? Validation::bogus : Validation::indeterminate;
  }

  Validation expansion_status(const Zone& zone, const Rrsig& sig, const std::string& owner,
                              const Records& authorities) {
    const auto labels = label_count(owner);
    if (sig.labels >= labels) return Validation::secure;
    if (owner.starts_with("*.") && sig.labels + std::size_t{1} == labels) return Validation::secure;
    for (const auto& n : authentic_nsecs(zone, authorities)) {
      if (covers_name(n, owner) && !is_under(norm_name(n.next), owner)) return Validation::secure;
    }
    const auto nsec3 = authentic_nsec3s(zone, authorities);
    if (nsec3.records.empty()) return Validation::bogus;
    if (nsec3.iterations > kMaxNsec3Iterations) return Validation::insecure;
    const auto* c = nsec3.covering(ancestor_at(owner, labels - sig.labels - 1));
    if (c == nullptr) return Validation::bogus;
    return c->opt_out() ? Validation::insecure : Validation::secure;
  }

  static bool delegates(const std::vector<std::uint16_t>& types) {
    return type_listed(types, type_code(dns::Type::DNAME)) ||
           (type_listed(types, type_code(dns::Type::NS)) &&
            !type_listed(types, type_code(dns::Type::SOA)));
  }

  Validation denial_status(const std::string& name, std::uint16_t type, bool nxdomain,
                           const Records& authorities) {
    const Zone zone = walk(name, type == type_code(dns::Type::DS) && !name.empty());
    if (zone.status != Validation::secure) return zone.status;

    const auto lacks_type = [&](const std::vector<std::uint16_t>& types) {
      return !type_listed(types, type) && !type_listed(types, type_code(dns::Type::CNAME));
    };
    const auto verdict = [](bool ok) { return ok ? Validation::secure : Validation::bogus; };

    const auto nsecs = authentic_nsecs(zone, authorities);
    for (const auto& n : nsecs) {
      if (norm_name(n.owner) == name) return verdict(!nxdomain && lacks_type(n.types));
    }
    for (const auto& n : nsecs) {
      if (!covers_name(n, name)) continue;
      if (is_under(name, norm_name(n.owner)) && delegates(n.types)) return Validation::bogus;
      if (is_under(norm_name(n.next), name)) return verdict(!nxdomain);
      auto encloser = common_ancestor(name, n.owner);
      if (auto other = common_ancestor(name, n.next); label_count(other) > label_count(encloser)) {
        encloser = std::move(other);
      }
      const auto wildcard = wildcard_of(encloser);
      return verdict(std::ranges::any_of(nsecs, [&](const NsecRecord& w) {
        if (nxdomain) return covers_name(w, wildcard);
        return norm_name(w.owner) == wildcard && lacks_type(w.types);
      }));
    }

    const auto nsec3 = authentic_nsec3s(zone, authorities);
    if (nsec3.records.empty()) {
      return verifications_left_ > 0 ? Validation::bogus : Validation::indeterminate;
    }
    if (nsec3.iterations > kMaxNsec3Iterations) return Validation::insecure;
    if (const auto* m = nsec3.matching(name); m != nullptr) {
      return verdict(!nxdomain && lacks_type(m->types));
    }
    const auto labels = label_count(name);
    for (std::size_t drop = 1; drop <= labels - label_count(zone.name); ++drop) {
      const auto encloser = ancestor_at(name, drop);
      const auto* m = nsec3.matching(encloser);
      if (m == nullptr) continue;
      if (delegates(m->types)) return Validation::bogus;
      const auto* c = nsec3.covering(ancestor_at(name, drop - 1));
      if (c == nullptr) return Validation::bogus;
      if (c->opt_out()) return Validation::insecure;
      const auto wildcard = wildcard_of(encloser);
      if (nxdomain) return verdict(nsec3.covering(wildcard) != nullptr);
      const auto* w = nsec3.matching(wildcard);
      return verdict(w != nullptr && lacks_type(w->types));
    }
    return Validation::bogus;
  }

  static bool synthesized_from_dname(const dns::Record& rec, const Records& answers) {
    if (rec.type != type_code(dns::Type::CNAME)) return false;
    const auto owner = norm_name(rec.name);
    const auto target = dns::record_name_target(rec);
    if (!target) return false;
    for (const auto& dname : answers) {
      if (dname.type != type_code(dns::Type::DNAME)) continue;
      const auto from = norm_name(dname.name);
      const auto to = dns::record_name_target(dname);
      if (!to || from == owner || !is_under(owner, from)) continue;
      auto expected = owner.substr(0, owner.size() - from.size());
      if (from.empty()) expected.push_back('.');
      expected += norm_name(*to);
      if (norm_name(expected) == norm_name(*target)) return true;
    }
    return false;
  }

  const std::vector<TrustAnchor>& anchors_;
  const RecordFetch& fetch_;
  std::chrono::system_clock::time_point now_;
  int fetches_left_ = kMaxFetches;
  int verifications_left_ = kMaxVerifications;
  std::map<std::pair<std::string, std::uint16_t>, std::optional<Records>> fetched_;
  std::map<std::string, Zone> anchor_zones_;
  std::map<std::string, Step> steps_;
};

}

Validation validate_from_anchor(const dns::Message& response,
                                const std::vector<TrustAnchor>& anchors, const RecordFetch& fetch,
                                std::chrono::system_clock::time_point now) {
  return TopDownValidator(anchors, fetch, now).validate(response);
}

}
