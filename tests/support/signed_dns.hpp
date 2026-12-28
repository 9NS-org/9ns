#pragma once


#include <openssl/evp.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dns/dns.hpp"
#include "dns/dnssec.hpp"

namespace ninetest {

namespace dns = nine::dns;
using Records = std::vector<dns::Record>;

inline constexpr std::uint16_t code(dns::Type type) { return static_cast<std::uint16_t>(type); }

inline void put16(std::vector<std::uint8_t>& out, unsigned v) {
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xffU));
  out.push_back(static_cast<std::uint8_t>(v & 0xffU));
}

class SignedZone {
 public:
  explicit SignedZone(std::string name)
      : name_(std::move(name)),
        key_(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), &EVP_PKEY_free) {
    std::vector<std::uint8_t> raw(32);
    std::size_t size = raw.size();
    EVP_PKEY_get_raw_public_key(key_.get(), raw.data(), &size);
    dnskey_ = {name_, code(dns::Type::DNSKEY), dns::kClassIN, 300, {1, 1, 3, 15}};
    dnskey_.rdata.insert(dnskey_.rdata.end(), raw.begin(), raw.end());
    tag_ = nine::dnssec::dnskey_key_tag(dnskey_.rdata);
  }

  [[nodiscard]] const std::string& name() const { return name_; }

  [[nodiscard]] dns::Record ds() const {
    dns::Record out{name_, code(dns::Type::DS), dns::kClassIN, 300, {}};
    put16(out.rdata, tag_);
    out.rdata.push_back(15);
    out.rdata.push_back(2);
    const auto digest = nine::dnssec::ds_digest(2, name_, dnskey_.rdata).value();
    out.rdata.insert(out.rdata.end(), digest.begin(), digest.end());
    return out;
  }

  [[nodiscard]] std::string anchor() const {
    constexpr std::string_view kHex = "0123456789ABCDEF";
    std::string out = "DS " + name_ + " " + std::to_string(tag_) + " 15 2 ";
    for (const auto byte : nine::dnssec::ds_digest(2, name_, dnskey_.rdata).value()) {
      out.push_back(kHex[byte >> 4U]);
      out.push_back(kHex[byte & 15U]);
    }
    return out;
  }

  [[nodiscard]] Records dnskeys() const { return sign({dnskey_}); }

  [[nodiscard]] Records sign(Records rrset, int labels = -1) const {
    const auto now =
        static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(
                                       std::chrono::system_clock::now().time_since_epoch())
                                       .count());
    const std::string& owner = rrset.front().name;
    if (labels < 0) {
      labels = owner == "." ? 0 : static_cast<int>(std::count(owner.begin(), owner.end(), '.'));
    }
    dns::Record rec{owner, code(dns::Type::RRSIG), dns::kClassIN, rrset.front().ttl, {}};
    put16(rec.rdata, rrset.front().type);
    rec.rdata.push_back(15);
    rec.rdata.push_back(static_cast<std::uint8_t>(labels));
    for (const std::uint32_t v : {rrset.front().ttl, now + 3600, now - 3600}) {
      put16(rec.rdata, v >> 16U);
      put16(rec.rdata, v & 0xffffU);
    }
    put16(rec.rdata, tag_);
    const auto signer = dns::encode_name(name_);
    rec.rdata.insert(rec.rdata.end(), signer.begin(), signer.end());
    const auto parsed = nine::dnssec::parse_rrsig(rec).value();
    const auto data = nine::dnssec::canonical_rrset_data(rrset, parsed).value();
    std::vector<std::uint8_t> sig(64);
    std::size_t size = sig.size();
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestSignInit(ctx, nullptr, nullptr, nullptr, key_.get());
    EVP_DigestSign(ctx, sig.data(), &size, data.data(), data.size());
    EVP_MD_CTX_free(ctx);
    rec.rdata.insert(rec.rdata.end(), sig.begin(), sig.end());
    rrset.push_back(std::move(rec));
    return rrset;
  }

  [[nodiscard]] Records nsec(std::string owner, std::string_view next,
                             const std::vector<dns::Type>& types) const {
    dns::Record rec{std::move(owner), code(dns::Type::NSEC), dns::kClassIN, 300, {}};
    rec.rdata = dns::encode_name(next);
    append_bitmap(rec.rdata, types);
    return sign({std::move(rec)});
  }

  [[nodiscard]] Records nsec3(std::string_view name, bool covering, bool opt_out,
                              const std::vector<dns::Type>& types) const {
    auto hash = nine::dnssec::nsec3_hashed_name(name, 0, {}).value();
    auto next = hash;
    if (covering) --hash.back();
    ++next.back();
    dns::Record rec{base32hex(hash) + "." + name_, code(dns::Type::NSEC3), dns::kClassIN, 300, {}};
    rec.rdata = {1, static_cast<std::uint8_t>(opt_out ? 1 : 0), 0, 0,
                 0, static_cast<std::uint8_t>(next.size())};
    rec.rdata.insert(rec.rdata.end(), next.begin(), next.end());
    append_bitmap(rec.rdata, types);
    return sign({std::move(rec)});
  }

 private:
  static std::string base32hex(const std::vector<std::uint8_t>& in) {
    constexpr std::string_view kAlphabet = "0123456789abcdefghijklmnopqrstuv";
    std::string out;
    unsigned acc = 0;
    int bits = 0;
    for (const auto byte : in) {
      acc = (acc << 8U) | byte;
      for (bits += 8; bits >= 5; bits -= 5) out.push_back(kAlphabet[(acc >> (bits - 5)) & 31U]);
    }
    return out;
  }

  static void append_bitmap(std::vector<std::uint8_t>& out, const std::vector<dns::Type>& types) {
    std::vector<std::uint8_t> bits(8, 0);
    for (const auto type : types) {
      bits[code(type) / 8U] =
          static_cast<std::uint8_t>(bits[code(type) / 8U] | (0x80U >> (code(type) % 8U)));
    }
    out.push_back(0);
    out.push_back(static_cast<std::uint8_t>(bits.size()));
    out.insert(out.end(), bits.begin(), bits.end());
  }

  std::string name_;
  std::shared_ptr<EVP_PKEY> key_;
  dns::Record dnskey_;
  std::uint16_t tag_ = 0;
};

class SignedDns {
 public:
  SignedDns() {
    using enum dns::Type;
    const auto ip = [](std::string_view s) { return nine::IpAddr::parse(s).value(); };
    for (const auto* zone : {&root, &test, &signed_zone, &nsec3_zone}) {
      set(zone->name(), DNSKEY, zone->dnskeys());
    }
    set("test.", DS, root.sign({test.ds()}));
    set("signed.test.", DS, test.sign({signed_zone.ds()}));
    set("nsec3.test.", DS, test.sign({nsec3_zone.ds()}));
    set("unsigned.test.", DS, {}, test.nsec("unsigned.test.", "test.", {NS, RRSIG, NSEC}));

    set("www.signed.test.", A,
        signed_zone.sign({dns::make_a("www.signed.test.", ip("192.0.2.1"), 300)}));
    set("www.unsigned.test.", A, {dns::make_a("www.unsigned.test.", ip("192.0.2.2"), 300)});
    set("www.nsec3.test.", A,
        nsec3_zone.sign({dns::make_a("www.nsec3.test.", ip("192.0.2.3"), 300)}));

    auto alias =
        signed_zone.sign({dns::make_cname("alias.signed.test.", "www.unsigned.test.", 300)});
    alias.push_back(dns::make_a("www.unsigned.test.", ip("192.0.2.2"), 300));
    set("alias.signed.test.", A, std::move(alias));

    set("x.wild.signed.test.", A,
        signed_zone.sign({dns::make_a("x.wild.signed.test.", ip("192.0.2.4"), 300)}, 3),
        signed_zone.nsec("*.wild.signed.test.", "www.signed.test.", {A, RRSIG, NSEC}));

    const auto www_nsec = signed_zone.nsec("www.signed.test.", "signed.test.", {A, RRSIG, NSEC});
    const auto apex_nsec =
        signed_zone.nsec("signed.test.", "alias.signed.test.", {NS, SOA, RRSIG, NSEC, DNSKEY});
    for (const auto type : {AAAA, DS}) set("www.signed.test.", type, {}, www_nsec);
    auto nxdomain =
        signed_zone.nsec("alias.signed.test.", "*.wild.signed.test.", {CNAME, RRSIG, NSEC});
    nxdomain.insert(nxdomain.end(), apex_nsec.begin(), apex_nsec.end());
    for (const auto type : {A, DS}) set("nope.signed.test.", type, {}, nxdomain, 3);

    for (const auto type : {AAAA, DS}) {
      set("www.nsec3.test.", type, {},
          nsec3_zone.nsec3("www.nsec3.test.", false, false, {A, RRSIG}));
    }
    set("opt.nsec3.test.", DS, {}, nsec3_zone.nsec3("opt.nsec3.test.", true, true, {}));
    set("www.opt.nsec3.test.", A, {dns::make_a("www.opt.nsec3.test.", ip("192.0.2.5"), 300)});
  }

  [[nodiscard]] dns::Message answer(std::string_view name, std::uint16_t type) const {
    dns::Message out;
    std::string fqdn(name);
    if (fqdn.empty() || fqdn.back() != '.') fqdn.push_back('.');
    if (const auto it = data_.find({fqdn, type}); it != data_.end()) out = it->second;
    out.header.qr = true;
    out.header.ra = true;
    out.questions.clear();
    out.add_question(fqdn, type);
    return out;
  }

  [[nodiscard]] nine::dnssec::RecordFetch fetch() const {
    return [this](std::string_view name, std::uint16_t type) -> std::optional<Records> {
      auto msg = answer(name, type);
      msg.answers.insert(msg.answers.end(), msg.authorities.begin(), msg.authorities.end());
      return msg.answers;
    };
  }

  void set(const std::string& name, dns::Type type, Records answers, Records authorities = {},
           std::uint16_t rcode = 0) {
    dns::Message msg;
    msg.answers = std::move(answers);
    msg.authorities = std::move(authorities);
    msg.set_rcode(rcode);
    data_[{name, code(type)}] = std::move(msg);
  }

  SignedZone root{"."};
  SignedZone test{"test."};
  SignedZone signed_zone{"signed.test."};
  SignedZone nsec3_zone{"nsec3.test."};

 private:
  std::map<std::pair<std::string, std::uint16_t>, dns::Message> data_;
};

}
