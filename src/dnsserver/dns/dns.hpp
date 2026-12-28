#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/net.hpp"
#include "core/service.hpp"

namespace nine::dns {

inline constexpr std::uint16_t kClassIN = 1;
inline constexpr std::uint16_t kClassCH = 3;
inline constexpr std::uint16_t kClassANY = 255;

inline constexpr std::size_t kMaxUdpResponse = 1232;

enum class Type : std::uint16_t {
  A = 1,
  NS = 2,
  CNAME = 5,
  SOA = 6,
  PTR = 12,
  MX = 15,
  TXT = 16,
  AAAA = 28,
  SRV = 33,
  NAPTR = 35,
  DNAME = 39,
  OPT = 41,
  DS = 43,
  RRSIG = 46,
  NSEC = 47,
  DNSKEY = 48,
  NSEC3 = 50,
  NSEC3PARAM = 51,
  TLSA = 52,
  SVCB = 64,
  HTTPS = 65,
  CAA = 257,
  ANY = 255,
};

enum class RCode : std::uint16_t {
  NoError = 0,
  FormErr = 1,
  ServFail = 2,
  NXDomain = 3,
  NotImp = 4,
  Refused = 5,
};

struct Header {
  std::uint16_t id = 0;
  bool qr = false;
  std::uint8_t opcode = 0;
  bool aa = false;
  bool tc = false;
  bool rd = false;
  bool ra = false;
  bool ad = false;
  bool cd = false;
  std::uint16_t rcode = 0;
};

struct Question {
  std::string name;
  std::uint16_t type = 0;
  std::uint16_t cls = kClassIN;
};

struct Record {
  std::string name;
  std::uint16_t type = 0;
  std::uint16_t cls = kClassIN;
  std::uint32_t ttl = 0;
  std::vector<std::uint8_t> rdata;
};

struct Edns {
  std::uint16_t udp_size = 1232;
  std::uint8_t ext_rcode = 0;
  std::uint8_t version = 0;
  std::uint16_t flags = 0;
  std::vector<std::uint8_t> data;
};

struct Message {
  Header header;
  std::vector<Question> questions;
  std::vector<Record> answers;
  std::vector<Record> authorities;
  std::vector<Record> additionals;
  std::optional<Edns> edns;

  static Result<Message> parse(std::string_view wire);
  [[nodiscard]] Result<std::vector<std::uint8_t>> serialize(std::size_t max_size = 65535,
                                                            bool compress = true) const;

  [[nodiscard]] std::uint16_t rcode() const noexcept;
  void set_rcode(std::uint16_t rcode) noexcept;
  [[nodiscard]] bool is_response() const noexcept { return header.qr; }
  void make_response() noexcept;

  void add_question(std::string name, std::uint16_t type, std::uint16_t cls = kClassIN);
  void add_answer(Record record);

  [[nodiscard]] std::vector<Record> find_answers(std::string_view name,
                                                 std::optional<std::uint16_t> type = {}) const;
  [[nodiscard]] static std::string normalize_name(std::string_view name);
};

std::vector<std::uint8_t> encode_name(std::string_view name);
Result<std::string> decode_name(std::string_view wire, std::size_t& offset);

Record make_a(std::string name, const IpAddr& addr, std::uint32_t ttl);
Record make_aaaa(std::string name, const IpAddr& addr, std::uint32_t ttl);
Record make_ptr(std::string name, std::string target, std::uint32_t ttl);
Record make_cname(std::string name, std::string target, std::uint32_t ttl);
Record make_txt(std::string name, std::vector<std::string> strings, std::uint32_t ttl);
Record make_srv(std::string name, std::uint16_t priority, std::uint16_t weight, std::uint16_t port,
                std::string target, std::uint32_t ttl);
Record make_soa(std::string name, std::string mname, std::string rname, std::uint32_t serial,
                std::uint32_t refresh, std::uint32_t retry, std::uint32_t expire,
                std::uint32_t minimum, std::uint32_t ttl);
Record make_mx(std::string name, std::uint16_t preference, std::string exchange, std::uint32_t ttl);
Record make_opt(const Edns& edns);

std::optional<IpAddr> record_a(const Record& rec);
std::optional<IpAddr> record_aaaa(const Record& rec);
std::optional<std::string> record_name_target(const Record& rec);
std::optional<std::string> record_txt_text(const Record& rec);
std::optional<Edns> parse_opt(const Record& rec);

Message make_query(std::string name, std::uint16_t type, std::uint16_t id = 0);
std::vector<std::uint8_t> make_error_response(std::string_view query, std::uint16_t rcode);

[[nodiscard]] bool is_query(std::string_view packet) noexcept;

[[nodiscard]] bool is_reply_to(std::string_view query, std::string_view reply) noexcept;

std::string type_name(std::uint16_t type);
std::string class_name(std::uint16_t cls);
std::string rcode_name(std::uint16_t rcode);
Result<std::uint16_t> type_from_name(std::string_view name);

}
