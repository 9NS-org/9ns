#include "dns/dns.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <limits>
#include <map>
#include <span>

namespace nine::dns {

namespace {

inline constexpr std::size_t kMaxNameWireLen = 255;
inline constexpr std::size_t kMaxMessageSectionCount = 4096;

std::uint16_t rd16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::uint32_t rd32(const std::uint8_t* p) {
  return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
         (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

void wr16(std::vector<std::uint8_t>& o, std::uint16_t v) {
  o.push_back(static_cast<std::uint8_t>(v >> 8));
  o.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

void wr32(std::vector<std::uint8_t>& o, std::uint32_t v) {
  o.push_back(static_cast<std::uint8_t>(v >> 24));
  o.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
  o.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
  o.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

std::uint8_t lower(std::uint8_t c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<std::uint8_t>(c + ('a' - 'A')) : c;
}

std::string lower_name(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) out.push_back(static_cast<char>(lower(static_cast<std::uint8_t>(c))));
  while (!out.empty() && out.back() == '.') out.pop_back();
  return out;
}

Result<std::string> decode_name_impl(std::string_view wire, std::size_t& off,
                                     std::size_t& consumed) {
  std::size_t pos = off;
  std::size_t original_end = off;
  bool jumped = false;
  std::size_t jumps = 0;
  std::size_t wire_len = 0;
  std::string name;
  while (true) {
    if (pos >= wire.size()) return std::unexpected("dns: truncated name");
    if (++wire_len > kMaxNameWireLen) return std::unexpected("dns: name too long");
    const auto len = static_cast<std::uint8_t>(wire[pos]);
    if (len == 0) {
      ++pos;
      if (!jumped) original_end = pos;
      break;
    }
    if ((len & 0xC0) == 0xC0) {
      if (pos + 1 >= wire.size()) return std::unexpected("dns: truncated compression pointer");
      const std::size_t ptr =
          (static_cast<std::size_t>(len & 0x3F) << 8) | static_cast<std::uint8_t>(wire[pos + 1]);
      if (ptr >= wire.size()) return std::unexpected("dns: compression pointer out of range");
      if (ptr >= pos) return std::unexpected("dns: compression pointer not backward");
      if (++jumps > 128) return std::unexpected("dns: compression pointer loop");
      if (!jumped) {
        original_end = pos + 2;
        jumped = true;
      }
      pos = ptr;
      continue;
    }
    if ((len & 0xC0) != 0) return std::unexpected("dns: unsupported label type");
    if (len > 63 || pos + 1 + len > wire.size())
      return std::unexpected("dns: invalid label length");
    if (wire_len + len > kMaxNameWireLen) return std::unexpected("dns: name too long");
    wire_len += len;
    if (!name.empty()) name.push_back('.');
    name.append(wire.substr(pos + 1, len));
    pos += 1 + len;
    if (!jumped) original_end = pos;
  }
  off = original_end;
  consumed = original_end;
  return name;
}

std::vector<std::uint8_t> encode_name_raw(std::string_view name) {
  std::vector<std::uint8_t> out;
  if (name == "." || name.empty()) {
    out.push_back(0);
    return out;
  }
  std::size_t start = 0;
  while (start <= name.size()) {
    const auto dot = name.find('.', start);
    const auto label =
        dot == std::string_view::npos ? name.substr(start) : name.substr(start, dot - start);
    if (label.size() > 63) return {};
    if (!label.empty()) {
      out.push_back(static_cast<std::uint8_t>(label.size()));
      out.insert(out.end(), label.begin(), label.end());
    }
    if (dot == std::string_view::npos) break;
    start = dot + 1;
  }
  out.push_back(0);
  return out;
}

Result<std::vector<std::uint8_t>> decompress_rdata(std::string_view wire, std::size_t rdata_off,
                                                   std::size_t rdata_len, std::uint16_t type) {
  const std::size_t end = rdata_off + rdata_len;
  if (end > wire.size()) return std::unexpected("dns: rdata out of range");
  auto string_rdata = [&](std::size_t name_pos) -> Result<std::vector<std::uint8_t>> {
    std::size_t off = name_pos;
    auto target = decode_name(wire, off);
    if (!target) return std::unexpected(target.error());
    if (off > end) return std::unexpected("dns: compressed rdata name exceeds rdlength");
    auto enc = encode_name_raw(*target);
    if (enc.empty()) return std::unexpected("dns: invalid target name");
    return enc;
  };
  switch (type) {
    case 2:
    case 3:
    case 4:
    case 5:
    case 7:
    case 8:
    case 9:
    case 12:
    case 39:
      return string_rdata(rdata_off);
    case 6: {
      std::size_t off = rdata_off;
      auto mname = decode_name(wire, off);
      if (!mname) return std::unexpected(mname.error());
      if (off > end) return std::unexpected("dns: soa mname exceeds rdlength");
      auto rname = decode_name(wire, off);
      if (!rname) return std::unexpected(rname.error());
      if (off + 20 > end) return std::unexpected("dns: truncated soa");
      std::vector<std::uint8_t> out;
      auto a = encode_name_raw(*mname);
      auto b = encode_name_raw(*rname);
      if (a.empty() || b.empty()) return std::unexpected("dns: invalid soa name");
      out.insert(out.end(), a.begin(), a.end());
      out.insert(out.end(), b.begin(), b.end());
      out.insert(out.end(), wire.begin() + static_cast<std::ptrdiff_t>(off),
                 wire.begin() + static_cast<std::ptrdiff_t>(off + 20));
      return out;
    }
    case 15:
    case 18:
    case 21:
    case 36: {
      if (rdata_len < 2) return std::unexpected("dns: truncated preference record");
      auto encoded = string_rdata(rdata_off + 2);
      if (!encoded) return std::unexpected(encoded.error());
      std::vector<std::uint8_t> out(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                    wire.begin() + static_cast<std::ptrdiff_t>(rdata_off + 2));
      out.insert(out.end(), encoded->begin(), encoded->end());
      return out;
    }
    case 33: {
      if (rdata_len < 6) return std::unexpected("dns: truncated srv record");
      auto encoded = string_rdata(rdata_off + 6);
      if (!encoded) return std::unexpected(encoded.error());
      std::vector<std::uint8_t> out(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                    wire.begin() + static_cast<std::ptrdiff_t>(rdata_off + 6));
      out.insert(out.end(), encoded->begin(), encoded->end());
      return out;
    }
    case 35: {
      if (rdata_len < 4) return std::unexpected("dns: truncated naptr");
      std::size_t p = rdata_off + 4;
      for (int i = 0; i < 3; ++i) {
        if (p >= end) return std::unexpected("dns: truncated naptr string");
        const std::size_t l = wire[p];
        if (p + 1 + l > end) return std::unexpected("dns: truncated naptr string");
        p += 1 + l;
      }
      auto replacement = string_rdata(p);
      if (!replacement) return std::unexpected(replacement.error());
      std::vector<std::uint8_t> out(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                    wire.begin() + static_cast<std::ptrdiff_t>(p));
      out.insert(out.end(), replacement->begin(), replacement->end());
      return out;
    }
    case 46: {
      if (rdata_len < 18) return std::unexpected("dns: truncated rrsig");
      auto signer = string_rdata(rdata_off + 18);
      if (!signer) return std::unexpected(signer.error());
      std::vector<std::uint8_t> out(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                    wire.begin() + static_cast<std::ptrdiff_t>(rdata_off + 18));
      out.insert(out.end(), signer->begin(), signer->end());
      std::size_t sig_pos = rdata_off + 18;
      std::size_t ignored = sig_pos;
      auto tmp = decode_name(wire, sig_pos);
      if (!tmp) return std::unexpected(tmp.error());
      std::size_t sig_off = sig_pos;
      (void)ignored;
      if (sig_off > end) return std::unexpected("dns: rrsig signer exceeds rdlength");
      out.insert(out.end(), wire.begin() + static_cast<std::ptrdiff_t>(sig_off),
                 wire.begin() + static_cast<std::ptrdiff_t>(end));
      return out;
    }
    case 47: {
      std::size_t off = rdata_off;
      auto next = decode_name(wire, off);
      if (!next) return std::unexpected(next.error());
      auto enc = encode_name_raw(*next);
      std::vector<std::uint8_t> out = enc;
      if (off > end) return std::unexpected("dns: nsec name exceeds rdlength");
      out.insert(out.end(), wire.begin() + static_cast<std::ptrdiff_t>(off),
                 wire.begin() + static_cast<std::ptrdiff_t>(end));
      return out;
    }
    case 64:
    case 65: {
      if (rdata_len < 2) return std::unexpected("dns: truncated svcb");
      auto target = string_rdata(rdata_off + 2);
      if (!target) return std::unexpected(target.error());
      std::vector<std::uint8_t> out(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                    wire.begin() + static_cast<std::ptrdiff_t>(rdata_off + 2));
      out.insert(out.end(), target->begin(), target->end());
      std::size_t p = rdata_off + 2;
      std::size_t target_end = p;
      auto tmp = decode_name(wire, target_end);
      if (!tmp) return std::unexpected(tmp.error());
      if (target_end > end) return std::unexpected("dns: svcb target exceeds rdlength");
      out.insert(out.end(), wire.begin() + static_cast<std::ptrdiff_t>(target_end),
                 wire.begin() + static_cast<std::ptrdiff_t>(end));
      return out;
    }
    default:
      return std::vector<std::uint8_t>(wire.begin() + static_cast<std::ptrdiff_t>(rdata_off),
                                       wire.begin() + static_cast<std::ptrdiff_t>(end));
  }
}

struct Writer {
  std::vector<std::uint8_t> out;
  bool compress = true;
  std::map<std::string, std::size_t, std::less<>> suffix_offsets;

  void name(std::string_view raw_name) {
    if (raw_name == "." || raw_name.empty()) {
      out.push_back(0);
      return;
    }
    std::vector<std::string_view> labels;
    std::size_t start = 0;
    while (start <= raw_name.size()) {
      const auto dot = raw_name.find('.', start);
      const auto label = dot == std::string_view::npos ? raw_name.substr(start)
                                                       : raw_name.substr(start, dot - start);
      if (!label.empty()) labels.push_back(label);
      if (dot == std::string_view::npos) break;
      start = dot + 1;
    }
    for (std::size_t i = 0; i < labels.size(); ++i) {
      std::string suffix;
      for (std::size_t j = i; j < labels.size(); ++j) {
        if (!suffix.empty()) suffix.push_back('.');
        for (char c : labels[j]) {
          suffix.push_back(static_cast<char>(lower(static_cast<std::uint8_t>(c))));
        }
      }
      if (compress) {
        auto it = suffix_offsets.find(suffix);
        if (it != suffix_offsets.end() && it->second < 0x4000) {
          const auto ptr = static_cast<std::uint16_t>(0xC000 | it->second);
          wr16(out, ptr);
          return;
        }
      }
      if (out.size() < 0x4000) suffix_offsets.emplace(suffix, out.size());
      const auto& label = labels[i];
      if (label.size() > 63) return;
      out.push_back(static_cast<std::uint8_t>(label.size()));
      out.insert(out.end(), label.begin(), label.end());
    }
    out.push_back(0);
  }
};

Result<> validate_record_owner(const Record& r) {
  if (r.name.empty()) return std::unexpected("dns: empty record owner name");
  auto enc = encode_name_raw(r.name);
  if (enc.empty()) return std::unexpected("dns: invalid record owner name");
  return {};
}

}

std::string Message::normalize_name(std::string_view name) { return lower_name(name); }

std::vector<std::uint8_t> encode_name(std::string_view name) { return encode_name_raw(name); }

bool is_query(std::string_view packet) noexcept {
  return packet.size() >= 12 && (static_cast<std::uint8_t>(packet[2]) & 0x80U) == 0;
}

bool is_reply_to(std::string_view query, std::string_view reply) noexcept {
  if (query.size() < 12 || reply.size() < 12) return false;
  const auto at = [](std::string_view s, std::size_t i) { return static_cast<std::uint8_t>(s[i]); };
  if (at(reply, 0) != at(query, 0) || at(reply, 1) != at(query, 1)) return false;
  if ((at(reply, 2) & 0x80U) == 0) return false;

  const auto count = [&at](std::string_view s, std::size_t i) {
    return (static_cast<unsigned>(at(s, i)) << 8) | at(s, i + 1);
  };
  if (count(reply, 4) == 0) {
    return (at(reply, 3) & 0x0FU) != 0 && count(reply, 6) == 0 && count(reply, 8) == 0;
  }
  if (count(query, 4) != 1 || count(reply, 4) != 1) return false;

  std::size_t pos = 12;
  while (true) {
    if (pos >= query.size() || pos >= reply.size()) return false;
    const std::uint8_t len = at(query, pos);
    if (len > 63 || at(reply, pos) != len) return false;
    ++pos;
    if (len == 0) break;
    if (pos + len > query.size() || pos + len > reply.size()) return false;
    for (std::size_t i = 0; i < len; ++i, ++pos) {
      if (lower(at(query, pos)) != lower(at(reply, pos))) return false;
    }
  }
  return pos + 4 <= query.size() && pos + 4 <= reply.size() &&
         query.substr(pos, 4) == reply.substr(pos, 4);
}

Result<std::string> decode_name(std::string_view wire, std::size_t& offset) {
  std::size_t consumed = offset;
  auto res = decode_name_impl(wire, offset, consumed);
  return res;
}

std::uint16_t Message::rcode() const noexcept {
  std::uint16_t rc = static_cast<std::uint16_t>(header.rcode & 0x0Fu);
  if (edns) {
    rc = static_cast<std::uint16_t>(
        rc | static_cast<std::uint16_t>(static_cast<std::uint16_t>(edns->ext_rcode) << 4));
  }
  return rc;
}

void Message::set_rcode(std::uint16_t code) noexcept {
  header.rcode = code & 0x0F;
  if (edns) edns->ext_rcode = static_cast<std::uint8_t>((code >> 4) & 0xFF);
}

void Message::make_response() noexcept { header.qr = true; }

void Message::add_question(std::string name, std::uint16_t type, std::uint16_t cls) {
  questions.push_back(Question{std::move(name), type, cls});
}

void Message::add_answer(Record record) { answers.push_back(std::move(record)); }

std::vector<Record> Message::find_answers(std::string_view name,
                                          std::optional<std::uint16_t> type) const {
  const std::string target = normalize_name(name);
  std::vector<Record> out;
  for (const auto& r : answers) {
    if (normalize_name(r.name) != target) continue;
    if (type && r.type != *type) continue;
    out.push_back(r);
  }
  return out;
}

Record make_a(std::string name, const IpAddr& addr, std::uint32_t ttl) {
  Record r{std::move(name), static_cast<std::uint16_t>(Type::A), kClassIN, ttl, {}};
  if (addr.valid && !addr.is_v6) r.rdata.assign(addr.bytes.begin(), addr.bytes.begin() + 4);
  return r;
}

Record make_aaaa(std::string name, const IpAddr& addr, std::uint32_t ttl) {
  Record r{std::move(name), static_cast<std::uint16_t>(Type::AAAA), kClassIN, ttl, {}};
  if (addr.valid && addr.is_v6) r.rdata.assign(addr.bytes.begin(), addr.bytes.begin() + 16);
  return r;
}

Record make_ptr(std::string name, std::string target, std::uint32_t ttl) {
  return Record{std::move(name), static_cast<std::uint16_t>(Type::PTR), kClassIN, ttl,
                encode_name_raw(target)};
}

Record make_cname(std::string name, std::string target, std::uint32_t ttl) {
  return Record{std::move(name), static_cast<std::uint16_t>(Type::CNAME), kClassIN, ttl,
                encode_name_raw(target)};
}

Record make_txt(std::string name, std::vector<std::string> strings, std::uint32_t ttl) {
  std::vector<std::uint8_t> rdata;
  for (const auto& s : strings) {
    const std::size_t len = std::min<std::size_t>(s.size(), 255);
    rdata.push_back(static_cast<std::uint8_t>(len));
    rdata.insert(rdata.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(len));
  }
  return Record{std::move(name), static_cast<std::uint16_t>(Type::TXT), kClassIN, ttl,
                std::move(rdata)};
}

Record make_srv(std::string name, std::uint16_t priority, std::uint16_t weight, std::uint16_t port,
                std::string target, std::uint32_t ttl) {
  std::vector<std::uint8_t> rdata;
  wr16(rdata, priority);
  wr16(rdata, weight);
  wr16(rdata, port);
  auto enc = encode_name_raw(target);
  rdata.insert(rdata.end(), enc.begin(), enc.end());
  return Record{std::move(name), static_cast<std::uint16_t>(Type::SRV), kClassIN, ttl,
                std::move(rdata)};
}

Record make_soa(std::string name, std::string mname, std::string rname, std::uint32_t serial,
                std::uint32_t refresh, std::uint32_t retry, std::uint32_t expire,
                std::uint32_t minimum, std::uint32_t ttl) {
  std::vector<std::uint8_t> rdata;
  auto m = encode_name_raw(mname);
  auto r = encode_name_raw(rname);
  rdata.insert(rdata.end(), m.begin(), m.end());
  rdata.insert(rdata.end(), r.begin(), r.end());
  wr32(rdata, serial);
  wr32(rdata, refresh);
  wr32(rdata, retry);
  wr32(rdata, expire);
  wr32(rdata, minimum);
  return Record{std::move(name), static_cast<std::uint16_t>(Type::SOA), kClassIN, ttl,
                std::move(rdata)};
}

Record make_mx(std::string name, std::uint16_t preference, std::string exchange,
               std::uint32_t ttl) {
  std::vector<std::uint8_t> rdata;
  wr16(rdata, preference);
  auto enc = encode_name_raw(exchange);
  rdata.insert(rdata.end(), enc.begin(), enc.end());
  return Record{std::move(name), static_cast<std::uint16_t>(Type::MX), kClassIN, ttl,
                std::move(rdata)};
}

Record make_opt(const Edns& edns) {
  Record r;
  r.name = ".";
  r.type = static_cast<std::uint16_t>(Type::OPT);
  r.cls = edns.udp_size;
  r.ttl = (static_cast<std::uint32_t>(edns.ext_rcode) << 24) |
          (static_cast<std::uint32_t>(edns.version) << 16) | edns.flags;
  r.rdata = edns.data;
  return r;
}

std::optional<Edns> parse_opt(const Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(Type::OPT)) return std::nullopt;
  Edns e;
  e.udp_size = rec.cls;
  e.ext_rcode = static_cast<std::uint8_t>(rec.ttl >> 24);
  e.version = static_cast<std::uint8_t>((rec.ttl >> 16) & 0xFF);
  e.flags = static_cast<std::uint16_t>(rec.ttl & 0xFFFF);
  e.data = rec.rdata;
  return e;
}

std::optional<IpAddr> record_a(const Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(Type::A) || rec.rdata.size() != 4) return std::nullopt;
  IpAddr ip;
  std::copy_n(rec.rdata.begin(), 4, ip.bytes.begin());
  ip.is_v6 = false;
  ip.valid = true;
  return ip;
}

std::optional<IpAddr> record_aaaa(const Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(Type::AAAA) || rec.rdata.size() != 16)
    return std::nullopt;
  IpAddr ip;
  std::copy_n(rec.rdata.begin(), 16, ip.bytes.begin());
  ip.is_v6 = true;
  ip.valid = true;
  return ip;
}

std::optional<std::string> record_name_target(const Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(Type::CNAME) &&
      rec.type != static_cast<std::uint16_t>(Type::PTR) &&
      rec.type != static_cast<std::uint16_t>(Type::NS) &&
      rec.type != static_cast<std::uint16_t>(Type::DNAME)) {
    return std::nullopt;
  }
  std::string_view wire(reinterpret_cast<const char*>(rec.rdata.data()), rec.rdata.size());
  std::size_t off = 0;
  auto name = decode_name(wire, off);
  if (!name || off != rec.rdata.size()) return std::nullopt;
  return *name;
}

std::optional<std::string> record_txt_text(const Record& rec) {
  if (rec.type != static_cast<std::uint16_t>(Type::TXT)) return std::nullopt;
  std::string out;
  std::size_t pos = 0;
  while (pos < rec.rdata.size()) {
    const std::size_t len = rec.rdata[pos++];
    if (pos + len > rec.rdata.size()) return std::nullopt;
    out.append(reinterpret_cast<const char*>(rec.rdata.data() + pos), len);
    pos += len;
  }
  return out;
}

Result<Message> Message::parse(std::string_view wire) {
  if (wire.size() < 12) return std::unexpected("dns: message shorter than header");
  if (wire.size() > 65535) return std::unexpected("dns: message too large");
  const auto* p = reinterpret_cast<const std::uint8_t*>(wire.data());
  Message m;
  m.header.id = rd16(p);
  const std::uint16_t f = rd16(p + 2);
  m.header.qr = (f & 0x8000) != 0;
  m.header.opcode = static_cast<std::uint8_t>((f >> 11) & 0x0F);
  m.header.aa = (f & 0x0400) != 0;
  m.header.tc = (f & 0x0200) != 0;
  m.header.rd = (f & 0x0100) != 0;
  m.header.ra = (f & 0x0080) != 0;
  m.header.ad = (f & 0x0020) != 0;
  m.header.cd = (f & 0x0010) != 0;
  m.header.rcode = f & 0x0F;
  const std::uint16_t qd = rd16(p + 4);
  const std::uint16_t an = rd16(p + 6);
  const std::uint16_t ns = rd16(p + 8);
  const std::uint16_t ar = rd16(p + 10);

  if (static_cast<std::size_t>(qd) + an + ns + ar > kMaxMessageSectionCount) {
    return std::unexpected("dns: too many records");
  }
  std::size_t off = 12;
  m.questions.reserve(qd);
  for (std::uint16_t i = 0; i < qd; ++i) {
    auto name = decode_name(wire, off);
    if (!name) return std::unexpected(name.error());
    if (off + 4 > wire.size()) return std::unexpected("dns: truncated question");
    Question q{*name, rd16(p + off), rd16(p + off + 2)};
    off += 4;
    m.questions.push_back(std::move(q));
  }

  auto parse_records = [&](std::uint16_t count, std::vector<Record>& dest) -> Result<> {
    dest.reserve(std::min<std::size_t>(count, kMaxMessageSectionCount));
    for (std::uint16_t i = 0; i < count; ++i) {
      auto name = decode_name(wire, off);
      if (!name) return std::unexpected(name.error());
      if (off + 10 > wire.size()) return std::unexpected("dns: truncated resource record");
      Record r;
      r.name = *name;
      r.type = rd16(p + off);
      r.cls = rd16(p + off + 2);
      r.ttl = rd32(p + off + 4);
      const std::uint16_t rdlen = rd16(p + off + 8);
      off += 10;
      if (off + rdlen > wire.size()) return std::unexpected("dns: truncated resource record data");
      auto data = decompress_rdata(wire, off, rdlen, r.type);
      if (!data) return std::unexpected(data.error());
      r.rdata = std::move(*data);
      off += rdlen;
      if (r.type == static_cast<std::uint16_t>(Type::OPT) && !m.edns) {
        m.edns = parse_opt(r);
      } else {
        dest.push_back(std::move(r));
      }
    }
    return {};
  };
  if (auto res = parse_records(an, m.answers); !res) return std::unexpected(res.error());
  if (auto res = parse_records(ns, m.authorities); !res) return std::unexpected(res.error());
  if (auto res = parse_records(ar, m.additionals); !res) return std::unexpected(res.error());
  if (off != wire.size()) {
  }
  return m;
}

Result<std::vector<std::uint8_t>> Message::serialize(std::size_t max_size, bool compress) const {
  if (max_size > 65535) max_size = 65535;
  if (max_size < 12) return std::unexpected("dns: max size too small");
  Writer w;
  w.compress = compress;
  w.out.resize(12, 0);
  const auto id = header.id;
  w.out[0] = static_cast<std::uint8_t>(id >> 8);
  w.out[1] = static_cast<std::uint8_t>(id & 0xFF);
  std::uint16_t flags = static_cast<std::uint16_t>(header.rcode & 0x0F);
  if (header.qr) flags |= 0x8000;
  flags |= static_cast<std::uint16_t>((header.opcode & 0x0F) << 11);
  if (header.aa) flags |= 0x0400;
  if (header.tc) flags |= 0x0200;
  if (header.rd) flags |= 0x0100;
  if (header.ra) flags |= 0x0080;
  if (header.ad) flags |= 0x0020;
  if (header.cd) flags |= 0x0010;
  w.out[2] = static_cast<std::uint8_t>(flags >> 8);
  w.out[3] = static_cast<std::uint8_t>(flags & 0xFF);

  std::uint16_t qd = static_cast<std::uint16_t>(std::min<std::size_t>(questions.size(), 65535));
  std::uint16_t an = 0;
  std::uint16_t ns = 0;
  std::uint16_t ar = 0;

  auto write_question = [&](const Question& q) -> Result<> {
    const auto encoded = encode_name_raw(q.name);
    if (encoded.empty()) return std::unexpected("dns: invalid question name");
    if (encoded.size() > kMaxNameWireLen) return std::unexpected("dns: name too long");
    w.name(q.name);
    wr16(w.out, q.type);
    wr16(w.out, q.cls);
    if (w.out.size() > max_size) return std::unexpected("dns: message exceeds max size");
    return {};
  };
  auto write_record = [&](const Record& r) -> Result<> {
    auto valid = validate_record_owner(r);
    if (!valid) return std::unexpected(valid.error());
    if (r.rdata.size() > 65535) return std::unexpected("dns: rdata too long");
    w.name(r.name);
    wr16(w.out, r.type);
    wr16(w.out, r.cls);
    wr32(w.out, r.ttl);
    wr16(w.out, static_cast<std::uint16_t>(r.rdata.size()));
    w.out.insert(w.out.end(), r.rdata.begin(), r.rdata.end());
    if (w.out.size() > max_size) return std::unexpected("dns: message exceeds max size");
    return {};
  };

  bool truncated = false;
  std::uint16_t written_qd = 0;
  for (std::uint16_t i = 0; i < qd; ++i) {
    const auto before = w.out.size();
    if (auto r = write_question(questions[i]); !r) {
      if (r.error().find("exceeds max size") != std::string::npos) {
        w.out.resize(before);
        truncated = true;
        break;
      }
      return std::unexpected(r.error());
    }
    ++written_qd;
  }
  if (!truncated) {
    for (const auto& r : answers) {
      const auto before = w.out.size();
      if (auto res = write_record(r); !res) {
        w.out.resize(before);
        truncated = true;
        break;
      }
      ++an;
    }
  }
  if (!truncated) {
    for (const auto& r : authorities) {
      const auto before = w.out.size();
      if (auto res = write_record(r); !res) {
        w.out.resize(before);
        truncated = true;
        break;
      }
      ++ns;
    }
  }
  if (!truncated) {
    for (const auto& r : additionals) {
      const auto before = w.out.size();
      if (auto res = write_record(r); !res) {
        w.out.resize(before);
        truncated = true;
        break;
      }
      ++ar;
    }
  }
  if (edns) {
    const auto r = make_opt(*edns);
    const auto before = w.out.size();
    if (auto res = write_record(r); !res) {
      w.out.resize(before);
      truncated = true;
    } else {
      ++ar;
    }
  }
  if (truncated) {
    flags |= 0x0200;
    w.out[2] = static_cast<std::uint8_t>(flags >> 8);
    w.out[3] = static_cast<std::uint8_t>(flags & 0xFF);
  }
  w.out[4] = static_cast<std::uint8_t>(written_qd >> 8);
  w.out[5] = static_cast<std::uint8_t>(written_qd & 0xFF);
  w.out[6] = static_cast<std::uint8_t>(an >> 8);
  w.out[7] = static_cast<std::uint8_t>(an & 0xFF);
  w.out[8] = static_cast<std::uint8_t>(ns >> 8);
  w.out[9] = static_cast<std::uint8_t>(ns & 0xFF);
  w.out[10] = static_cast<std::uint8_t>(ar >> 8);
  w.out[11] = static_cast<std::uint8_t>(ar & 0xFF);
  return w.out;
}

Message make_query(std::string name, std::uint16_t type, std::uint16_t id) {
  Message m;
  m.header.id = id;
  m.header.rd = true;
  m.add_question(std::move(name), type);
  return m;
}

std::vector<std::uint8_t> make_error_response(std::string_view query, std::uint16_t rcode) {
  if (query.size() < 12) return std::vector<std::uint8_t>(12, 0);
  Message m;
  m.header.id = static_cast<std::uint16_t>((static_cast<std::uint8_t>(query[0]) << 8) |
                                           static_cast<std::uint8_t>(query[1]));
  m.header.qr = true;
  m.header.opcode = static_cast<std::uint8_t>((static_cast<std::uint8_t>(query[2]) >> 3) & 0x0F);
  m.header.rd = (static_cast<std::uint8_t>(query[2]) & 0x01) != 0;
  m.header.cd = (static_cast<std::uint8_t>(query[3]) & 0x10) != 0;
  m.header.ra = true;
  m.set_rcode(rcode);
  auto parsed = Message::parse(query);
  if (parsed) {
    if (!parsed->questions.empty()) m.questions = parsed->questions;
    m.edns = parsed->edns;
  }
  auto wire = m.serialize();
  if (!wire) return std::vector<std::uint8_t>(12, 0);
  return *wire;
}

std::string type_name(std::uint16_t type) {
  switch (static_cast<Type>(type)) {
    case Type::A:
      return "A";
    case Type::NS:
      return "NS";
    case Type::CNAME:
      return "CNAME";
    case Type::SOA:
      return "SOA";
    case Type::PTR:
      return "PTR";
    case Type::MX:
      return "MX";
    case Type::TXT:
      return "TXT";
    case Type::AAAA:
      return "AAAA";
    case Type::SRV:
      return "SRV";
    case Type::NAPTR:
      return "NAPTR";
    case Type::DNAME:
      return "DNAME";
    case Type::OPT:
      return "OPT";
    case Type::DS:
      return "DS";
    case Type::RRSIG:
      return "RRSIG";
    case Type::NSEC:
      return "NSEC";
    case Type::DNSKEY:
      return "DNSKEY";
    case Type::NSEC3:
      return "NSEC3";
    case Type::NSEC3PARAM:
      return "NSEC3PARAM";
    case Type::TLSA:
      return "TLSA";
    case Type::SVCB:
      return "SVCB";
    case Type::HTTPS:
      return "HTTPS";
    case Type::CAA:
      return "CAA";
    case Type::ANY:
      return "ANY";
  }
  return "TYPE" + std::to_string(type);
}

std::string class_name(std::uint16_t cls) {
  switch (cls) {
    case kClassIN:
      return "IN";
    case kClassCH:
      return "CH";
    case 2:
      return "CS";
    case 4:
      return "HS";
    case 254:
      return "NONE";
    case kClassANY:
      return "ANY";
    default:
      return "CLASS" + std::to_string(cls);
  }
}

std::string rcode_name(std::uint16_t rcode) {
  switch (rcode) {
    case 0:
      return "NOERROR";
    case 1:
      return "FORMERR";
    case 2:
      return "SERVFAIL";
    case 3:
      return "NXDOMAIN";
    case 4:
      return "NOTIMP";
    case 5:
      return "REFUSED";
    case 6:
      return "YXDOMAIN";
    case 7:
      return "YXRRSET";
    case 8:
      return "NXRRSET";
    case 9:
      return "NOTAUTH";
    case 10:
      return "NOTZONE";
    default:
      return "RCODE" + std::to_string(rcode);
  }
}

Result<std::uint16_t> type_from_name(std::string_view name) {
  std::string upper(name);
  for (char& c : upper) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  static constexpr std::pair<std::string_view, Type> kNames[] = {
      {"A", Type::A},           {"NS", Type::NS},       {"CNAME", Type::CNAME},
      {"SOA", Type::SOA},       {"PTR", Type::PTR},     {"MX", Type::MX},
      {"TXT", Type::TXT},       {"AAAA", Type::AAAA},   {"SRV", Type::SRV},
      {"NAPTR", Type::NAPTR},   {"DNAME", Type::DNAME}, {"OPT", Type::OPT},
      {"DS", Type::DS},         {"RRSIG", Type::RRSIG}, {"NSEC", Type::NSEC},
      {"DNSKEY", Type::DNSKEY}, {"NSEC3", Type::NSEC3}, {"NSEC3PARAM", Type::NSEC3PARAM},
      {"TLSA", Type::TLSA},     {"SVCB", Type::SVCB},   {"HTTPS", Type::HTTPS},
      {"CAA", Type::CAA},       {"ANY", Type::ANY},
  };
  for (const auto& [text, value] : kNames) {
    if (text == upper) return static_cast<std::uint16_t>(value);
  }
  if (upper.starts_with("TYPE")) {
    auto digits = upper.substr(4);
    if (digits.empty()) return std::unexpected("dns: invalid type name");
    std::uint32_t value = 0;
    for (char c : digits) {
      if (c < '0' || c > '9') return std::unexpected("dns: invalid type name");
      value = value * 10 + static_cast<std::uint32_t>(c - '0');
      if (value > 65535) return std::unexpected("dns: type out of range");
    }
    return static_cast<std::uint16_t>(value);
  }
  return std::unexpected("dns: unknown type name");
}

}
