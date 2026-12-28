#include "service/dnssvc.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <format>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "core/json_codec.hpp"
#include "dns/dns.hpp"
#include "dns/dnssec.hpp"
#include "net/dnsserve.hpp"
#include "util/byte_lru.hpp"

namespace nine::dnssvc {

std::string to_string(UpstreamMode mode) {
  switch (mode) {
    case UpstreamMode::fastest:
      return "fastest";
    case UpstreamMode::load_balancing:
      return "load_balancing";
    case UpstreamMode::parallel:
      return "parallel";
  }
  return "parallel";
}

std::optional<UpstreamMode> parse_upstream_mode(std::string_view s) {
  if (s == "fastest") return UpstreamMode::fastest;
  if (s == "load_balancing") return UpstreamMode::load_balancing;
  if (s == "parallel") return UpstreamMode::parallel;
  return std::nullopt;
}

namespace {

constexpr std::uint16_t kTypeA = 1;
constexpr std::uint16_t kTypeAAAA = 28;
constexpr std::uint16_t kTypeANY = 255;
constexpr std::uint16_t kClassIN = 1;
constexpr std::uint16_t kRcodeRefused = 5;
constexpr std::uint16_t kRcodeServFail = 2;
constexpr std::uint16_t kRcodeFormErr = 1;

struct Question {
  std::uint16_t id = 0;
  std::string name;
  std::uint16_t qtype = 0;
  std::uint16_t qclass = 0;
  std::size_t question_end = 0;
};

std::uint16_t read_u16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

void write_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v >> 8));
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

bool parse_name(std::string_view msg, std::size_t& off, std::string& name) {
  std::size_t pos = off;
  std::size_t end = off;
  bool jumped = false;
  std::size_t jumps = 0;
  name.clear();
  while (pos < msg.size()) {
    const std::uint8_t len = static_cast<std::uint8_t>(msg[pos]);
    if (len == 0) {
      ++pos;
      if (!jumped) end = pos;
      off = end;
      return true;
    }
    if ((len & 0xC0) == 0xC0) {
      if (pos + 1 >= msg.size()) return false;
      const std::size_t ptr =
          static_cast<std::size_t>(((len & 0x3F) << 8) | static_cast<std::uint8_t>(msg[pos + 1]));
      if (ptr >= msg.size()) return false;
      if (!jumped) {
        end = pos + 2;
        jumped = true;
      }
      pos = ptr;
      if (++jumps > 128) return false;
      continue;
    }
    if (len > 63 || pos + 1 + len > msg.size()) return false;
    if (!name.empty()) name.push_back('.');
    for (std::size_t i = 0; i < len; ++i) {
      char c = static_cast<char>(msg[pos + 1 + i]);
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      name.push_back(c);
    }
    pos += 1 + len;
    if (!jumped) end = pos;
  }
  return false;
}

std::optional<Question> parse_question(std::string_view msg) {
  if (msg.size() < 12) return std::nullopt;
  Question q;
  q.id = read_u16(reinterpret_cast<const std::uint8_t*>(msg.data()));
  std::size_t off = 12;
  if (!parse_name(msg, off, q.name)) return std::nullopt;
  if (off + 4 > msg.size()) return std::nullopt;
  const auto* p = reinterpret_cast<const std::uint8_t*>(msg.data() + off);
  q.qtype = read_u16(p);
  q.qclass = read_u16(p + 2);
  q.question_end = off + 4;
  return q;
}

std::string question_cache_key(std::string_view msg, const Question& q) {
  std::string key(msg.substr(12, q.question_end - 12));
  key.append(msg, 4, 2);
  std::size_t pos = 0;
  while (pos < key.size()) {
    const auto len = static_cast<unsigned char>(key[pos]);
    if (len == 0) break;
    if ((len & 0xC0) == 0xC0 || pos + 1 + len > key.size()) break;
    for (std::size_t i = 1; i <= len; ++i) {
      char& c = key[pos + i];
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    pos += 1 + len;
  }
  return key;
}

std::vector<std::uint8_t> encode_name(std::string_view name) {
  std::vector<std::uint8_t> out;
  std::size_t start = 0;
  while (start <= name.size()) {
    const auto dot = name.find('.', start);
    const std::string_view label =
        dot == std::string_view::npos ? name.substr(start) : name.substr(start, dot - start);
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

std::optional<std::uint16_t> random_id() {
  std::uint16_t id = 0;
  if (::getrandom(&id, sizeof(id), 0) != static_cast<ssize_t>(sizeof(id))) return std::nullopt;
  return id;
}

std::vector<std::uint8_t> make_query(std::string_view name, std::uint16_t qtype, std::uint16_t id) {
  std::vector<std::uint8_t> p;
  write_u16(p, id);
  write_u16(p, 0x0100);
  write_u16(p, 1);
  write_u16(p, 0);
  write_u16(p, 0);
  write_u16(p, 0);
  auto labels = encode_name(name);
  p.insert(p.end(), labels.begin(), labels.end());
  write_u16(p, qtype);
  write_u16(p, kClassIN);
  return p;
}

std::vector<std::uint8_t> make_error_response(std::string_view query, std::uint16_t rcode) {
  return dns::make_error_response(query, rcode);
}

int bind_socket(const AddrPort& addr, bool tcp) {
  const int type = (tcp ? SOCK_STREAM : SOCK_DGRAM) | SOCK_CLOEXEC;
  const int fd = ::socket(addr.addr.is_v6 ? AF_INET6 : AF_INET, type, 0);
  if (fd < 0) return -1;
  int one = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  if (addr.addr.is_v6) {
    ::setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof(one));
  }
  socklen_t len = 0;
  sockaddr_storage ss = addr.to_sockaddr(len);
  if (::bind(fd, reinterpret_cast<const sockaddr*>(&ss), len) != 0) {
    ::close(fd);
    return -1;
  }
  if (tcp && ::listen(fd, 64) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

AddrPort socket_addr(int fd) {
  sockaddr_storage ss{};
  socklen_t len = sizeof(ss);
  if (::getsockname(fd, reinterpret_cast<sockaddr*>(&ss), &len) != 0) {
    return {};
  }
  return AddrPort::from_sockaddr(reinterpret_cast<const sockaddr*>(&ss), len);
}

std::optional<AddrPort> parse_bootstrap_addr(std::string_view s) {
  if (auto ap = AddrPort::parse(s)) return ap;
  if (auto ip = IpAddr::parse(s)) return AddrPort{*ip, 53};
  return std::nullopt;
}

struct ParsedUpstream {
  bool is_ip = false;
  AddrPort addr;
  std::string host;
  std::uint16_t port = 53;
  bool tcp = false;
};

std::optional<ParsedUpstream> parse_upstream_addr(std::string_view raw) {
  bool tcp = false;
  if (const auto scheme_end = raw.find("://"); scheme_end != std::string_view::npos) {
    const std::string_view scheme = raw.substr(0, scheme_end);
    if (scheme == "udp" || scheme == "dns") {
      tcp = false;
    } else if (scheme == "tcp") {
      tcp = true;
    } else {
      return std::nullopt;
    }
    raw.remove_prefix(scheme_end + 3);
  }
  if (raw.empty()) return std::nullopt;
  if (auto ap = AddrPort::parse(raw)) {
    return ParsedUpstream{true, *ap, {}, ap->port, tcp};
  }
  if (auto ip = IpAddr::parse(raw)) {
    return ParsedUpstream{true, AddrPort{*ip, 53}, {}, 53, tcp};
  }
  if (raw.size() > 2 && raw.front() == '[' && raw.back() == ']') {
    if (auto ip = IpAddr::parse(raw.substr(1, raw.size() - 2))) {
      return ParsedUpstream{true, AddrPort{*ip, 53}, {}, 53, tcp};
    }
  }
  std::string_view host = raw;
  std::uint16_t port = 53;
  const auto colon = raw.rfind(':');
  if (colon != std::string_view::npos && raw.front() != '[') {
    const auto portPart = raw.substr(colon + 1);
    std::uint32_t value = 0;
    auto [ptr, ec] = std::from_chars(portPart.data(), portPart.data() + portPart.size(), value);
    if (ec == std::errc{} && ptr == portPart.data() + portPart.size() && value <= 65535) {
      port = static_cast<std::uint16_t>(value);
      host = raw.substr(0, colon);
    }
  }
  if (host.empty()) return std::nullopt;
  return ParsedUpstream{false, AddrPort{}, std::string(host), port, tcp};
}

std::vector<IpAddr> parse_dns_answers(std::string_view msg, std::uint16_t want_type) {
  std::vector<IpAddr> out;
  if (msg.size() < 12) return out;
  const auto* raw = reinterpret_cast<const std::uint8_t*>(msg.data());
  const std::uint16_t qd = read_u16(raw + 4);
  const std::uint16_t an = read_u16(raw + 6);
  std::size_t off = 12;
  std::string tmp;
  for (std::uint16_t i = 0; i < qd; ++i) {
    if (!parse_name(msg, off, tmp) || off + 4 > msg.size()) return out;
    off += 4;
  }
  for (std::uint16_t i = 0; i < an; ++i) {
    if (!parse_name(msg, off, tmp) || off + 10 > msg.size()) return out;
    const auto* p = reinterpret_cast<const std::uint8_t*>(msg.data() + off);
    const std::uint16_t type = read_u16(p);
    const std::uint16_t rclass = read_u16(p + 2);
    const std::uint16_t rdlen = read_u16(p + 8);
    off += 10;
    if (off + rdlen > msg.size()) return out;
    if (type == want_type && rclass == kClassIN) {
      IpAddr ip;
      if (type == kTypeA && rdlen == 4) {
        std::memcpy(ip.bytes.data(), msg.data() + off, 4);
        ip.is_v6 = false;
        ip.valid = true;
        out.push_back(ip);
      } else if (type == kTypeAAAA && rdlen == 16) {
        std::memcpy(ip.bytes.data(), msg.data() + off, 16);
        ip.is_v6 = true;
        ip.valid = true;
        out.push_back(ip);
      }
    }
    off += rdlen;
  }
  return out;
}

struct AnswerRecord {
  IpAddr ip;
  std::uint32_t ttl = 0;
};

std::vector<AnswerRecord> parse_answer_records(std::string_view msg, std::uint16_t want_type) {
  std::vector<AnswerRecord> out;
  if (msg.size() < 12) return out;
  const auto* raw = reinterpret_cast<const std::uint8_t*>(msg.data());
  const std::uint16_t qd = read_u16(raw + 4);
  const std::uint16_t an = read_u16(raw + 6);
  std::size_t off = 12;
  std::string tmp;
  for (std::uint16_t i = 0; i < qd; ++i) {
    if (!parse_name(msg, off, tmp) || off + 4 > msg.size()) return out;
    off += 4;
  }
  for (std::uint16_t i = 0; i < an; ++i) {
    if (!parse_name(msg, off, tmp) || off + 10 > msg.size()) return out;
    const auto* p = reinterpret_cast<const std::uint8_t*>(msg.data() + off);
    const std::uint16_t type = read_u16(p);
    const std::uint16_t rclass = read_u16(p + 2);
    const std::uint32_t ttl = (static_cast<std::uint32_t>(read_u16(p + 4)) << 16) | read_u16(p + 6);
    const std::uint16_t rdlen = read_u16(p + 8);
    off += 10;
    if (off + rdlen > msg.size()) return out;
    if (rclass == kClassIN) {
      IpAddr ip;
      if (type == kTypeA && want_type == kTypeA && rdlen == 4) {
        std::memcpy(ip.bytes.data(), msg.data() + off, 4);
        ip.is_v6 = false;
        ip.valid = true;
        out.push_back(AnswerRecord{ip, ttl});
      } else if (type == kTypeAAAA && want_type == kTypeAAAA && rdlen == 16) {
        std::memcpy(ip.bytes.data(), msg.data() + off, 16);
        ip.is_v6 = true;
        ip.valid = true;
        out.push_back(AnswerRecord{ip, ttl});
      }
    }
    off += rdlen;
  }
  return out;
}

std::chrono::seconds response_min_ttl(std::string_view msg) {
  if (msg.size() < 12) return std::chrono::seconds(0);
  const auto* raw = reinterpret_cast<const std::uint8_t*>(msg.data());
  const std::uint16_t qd = read_u16(raw + 4);
  const std::uint16_t an = read_u16(raw + 6);
  if (an == 0) return std::chrono::seconds(0);
  std::size_t off = 12;
  std::string tmp;
  for (std::uint16_t i = 0; i < qd; ++i) {
    if (!parse_name(msg, off, tmp) || off + 4 > msg.size()) return std::chrono::seconds(0);
    off += 4;
  }
  std::uint32_t min_ttl = UINT32_MAX;
  bool found = false;
  for (std::uint16_t i = 0; i < an; ++i) {
    if (!parse_name(msg, off, tmp) || off + 10 > msg.size()) break;
    const auto* p = reinterpret_cast<const std::uint8_t*>(msg.data() + off);
    const std::uint32_t ttl = (static_cast<std::uint32_t>(read_u16(p + 4)) << 16) | read_u16(p + 6);
    const std::uint16_t rdlen = read_u16(p + 8);
    off += 10;
    if (off + rdlen > msg.size()) break;
    off += rdlen;
    min_ttl = std::min(min_ttl, ttl);
    found = true;
  }
  if (!found) return std::chrono::seconds(0);
  return std::chrono::seconds(min_ttl);
}

void age_response_ttls(std::vector<std::uint8_t>& msg, std::uint32_t elapsed) {
  if (elapsed == 0 || msg.size() < 12) return;
  const std::string_view view(reinterpret_cast<const char*>(msg.data()), msg.size());
  const auto* raw = reinterpret_cast<const std::uint8_t*>(msg.data());
  const std::uint16_t qd = read_u16(raw + 4);
  const std::uint16_t sections[3] = {read_u16(raw + 6), read_u16(raw + 8), read_u16(raw + 10)};
  std::size_t off = 12;
  std::string tmp;
  for (std::uint16_t i = 0; i < qd; ++i) {
    if (!parse_name(view, off, tmp) || off + 4 > msg.size()) return;
    off += 4;
  }
  for (const auto count : sections) {
    for (std::uint16_t i = 0; i < count; ++i) {
      if (!parse_name(view, off, tmp) || off + 10 > msg.size()) return;
      const auto type = read_u16(msg.data() + off);
      const auto rdlen = read_u16(msg.data() + off + 8);
      if (type != 41) {
        std::uint32_t ttl = (static_cast<std::uint32_t>(read_u16(msg.data() + off + 4)) << 16) |
                            read_u16(msg.data() + off + 6);
        ttl = ttl > elapsed ? ttl - elapsed : 0;
        msg[off + 4] = static_cast<std::uint8_t>(ttl >> 24);
        msg[off + 5] = static_cast<std::uint8_t>(ttl >> 16);
        msg[off + 6] = static_cast<std::uint8_t>(ttl >> 8);
        msg[off + 7] = static_cast<std::uint8_t>(ttl);
      }
      off += 10;
      if (off + rdlen > msg.size()) return;
      off += rdlen;
    }
  }
}

bool message_truncated(std::string_view msg) noexcept {
  return msg.size() >= 3 && (static_cast<std::uint8_t>(msg[2]) & 0x02) != 0;
}

std::vector<std::uint8_t> make_query_with_qtype(std::string_view packet, std::uint16_t new_qtype) {
  std::vector<std::uint8_t> q(packet.begin(), packet.end());
  auto parsed = parse_question(packet);
  if (!parsed) return q;
  const std::size_t off = parsed->question_end - 4;
  if (off + 4 <= q.size()) {
    q[off] = static_cast<std::uint8_t>(new_qtype >> 8);
    q[off + 1] = static_cast<std::uint8_t>(new_qtype & 0xFF);
    q[off + 2] = static_cast<std::uint8_t>(kClassIN >> 8);
    q[off + 3] = static_cast<std::uint8_t>(kClassIN & 0xFF);
  }
  return q;
}

IpAddr dns64_address(const Prefix& prefix, const IpAddr& v4) {
  IpAddr out;
  out.is_v6 = true;
  out.valid = true;
  out.bytes = prefix.addr.bytes;
  const int bits = std::min<int>(prefix.bits, 128);
  for (int i = bits; i < 128; ++i) {
    out.bytes[static_cast<std::size_t>(i / 8)] &= static_cast<std::uint8_t>(~(1U << (7 - (i % 8))));
  }
  for (std::size_t i = 0; i < 4; ++i) out.bytes[12 + i] = v4.bytes[i];
  return out;
}

std::vector<std::uint8_t> synthesize_dns64(std::string_view query, std::string_view a_response,
                                           const Prefix& prefix) {
  const auto records = parse_answer_records(a_response, kTypeA);
  if (records.empty()) return {};
  std::vector<std::uint8_t> resp(query.begin(), query.end());
  if (resp.size() < 12) return {};
  std::size_t q_off = 12;
  while (q_off < resp.size() && resp[q_off] != 0) q_off += 1 + resp[q_off];
  if (q_off >= resp.size()) return {};
  q_off += 1;
  if (q_off + 4 > resp.size()) return {};
  q_off += 4;
  std::vector<std::uint8_t> additionals(resp.begin() + q_off, resp.end());
  const bool has_opt = additionals.size() >= 11 && additionals[0] == 0 && additionals[1] == 0 &&
                       additionals[2] == 41;
  if (!has_opt) additionals.clear();
  resp.resize(q_off);
  const std::uint8_t req_flags0 = resp[2];
  const std::uint8_t req_flags1 = resp[3];
  const std::uint16_t a_flags = static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(a_response[2]) << 8) | static_cast<std::uint8_t>(a_response[3]));
  const std::uint16_t rcode = a_flags & 0x000F;
  const std::uint16_t flags = static_cast<std::uint16_t>(
      0x8000 | (static_cast<std::uint16_t>(req_flags0 & 0x78) << 8) |
      (req_flags0 & 0x01 ? 0x0100 : 0) | 0x0080 | (req_flags1 & 0x10) | rcode);
  resp[2] = static_cast<std::uint8_t>(flags >> 8);
  resp[3] = static_cast<std::uint8_t>(flags & 0xFF);
  resp[4] = 0;
  resp[5] = 1;
  resp[6] = static_cast<std::uint8_t>(records.size() >> 8);
  resp[7] = static_cast<std::uint8_t>(records.size() & 0xFF);
  resp[8] = 0;
  resp[9] = 0;
  resp[10] = 0;
  resp[11] = static_cast<std::uint8_t>(has_opt ? 1 : 0);

  for (const auto& rec : records) {
    resp.push_back(0xC0);
    resp.push_back(0x0C);
    write_u16(resp, kTypeAAAA);
    write_u16(resp, kClassIN);
    write_u16(resp, static_cast<std::uint16_t>(rec.ttl >> 16));
    write_u16(resp, static_cast<std::uint16_t>(rec.ttl & 0xFFFF));
    write_u16(resp, 16);
    const auto v6 = dns64_address(prefix, rec.ip);
    resp.insert(resp.end(), v6.bytes.begin(), v6.bytes.end());
  }
  resp.insert(resp.end(), additionals.begin(), additionals.end());
  return resp;
}

std::optional<IpAddr> resolve_hostname(std::string_view host,
                                       const std::vector<AddrPort>& bootstraps,
                                       std::chrono::nanoseconds timeout, bool prefer_v6) {
  if (bootstraps.empty()) return std::nullopt;
  const auto bootstrap_id = random_id();
  if (!bootstrap_id) return std::nullopt;
  for (const bool v6 : {prefer_v6, !prefer_v6}) {
    const std::uint16_t qtype = v6 ? kTypeAAAA : kTypeA;
    const auto query = make_query(host, qtype, *bootstrap_id);
    const auto& bs = bootstraps.front();
    const int fd = ::socket(bs.addr.is_v6 ? AF_INET6 : AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) continue;
    socklen_t len = 0;
    sockaddr_storage ss = bs.to_sockaddr(len);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&ss), len) == 0 &&
        ::send(fd, query.data(), query.size(), 0) >= 0) {
      const int ms = static_cast<int>(std::clamp<std::int64_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(timeout).count(), 1, 30000));
      pollfd pfd{fd, POLLIN, 0};
      if (::poll(&pfd, 1, ms) > 0) {
        std::array<char, 4096> buf{};
        const ssize_t n = ::recv(fd, buf.data(), buf.size(), 0);
        if (n > 0 && dns::is_reply_to(std::string_view(reinterpret_cast<const char*>(query.data()),
                                                       query.size()),
                                      std::string_view(buf.data(), static_cast<std::size_t>(n)))) {
          auto ips =
              parse_dns_answers(std::string_view(buf.data(), static_cast<std::size_t>(n)), qtype);
          if (!ips.empty()) {
            ::close(fd);
            return ips.front();
          }
        }
      }
    }
    ::close(fd);
  }
  return std::nullopt;
}

int connect_tcp_nonblock(const AddrPort& up, std::chrono::steady_clock::time_point deadline) {
  const int fd =
      ::socket(up.addr.is_v6 ? AF_INET6 : AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  socklen_t len = 0;
  sockaddr_storage ss = up.to_sockaddr(len);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&ss), len) != 0) {
    if (errno != EINPROGRESS) {
      ::close(fd);
      return -1;
    }
    for (;;) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= deadline) {
        ::close(fd);
        return -1;
      }
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
      pollfd pfd{fd, POLLOUT, 0};
      const int ready = ::poll(&pfd, 1, static_cast<int>(std::max<std::int64_t>(ms, 1)));
      if (ready < 0 && errno == EINTR) continue;
      if (ready <= 0) {
        ::close(fd);
        return -1;
      }
      int err = 0;
      socklen_t err_len = sizeof(err);
      if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &err_len) != 0 || err != 0) {
        ::close(fd);
        return -1;
      }
      break;
    }
  }
  return fd;
}

bool write_all_until(int fd, const std::uint8_t* data, std::size_t n,
                     std::chrono::steady_clock::time_point deadline) {
  std::size_t done = 0;
  while (done < n) {
    const ssize_t w = ::send(fd, data + done, n - done, MSG_NOSIGNAL);
    if (w > 0) {
      done += static_cast<std::size_t>(w);
      continue;
    }
    if (w < 0 && errno == EINTR) continue;
    if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= deadline) return false;
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
      pollfd pfd{fd, POLLOUT, 0};
      const int ready = ::poll(&pfd, 1, static_cast<int>(std::max<std::int64_t>(ms, 1)));
      if (ready < 0 && errno == EINTR) continue;
      if (ready <= 0) return false;
      continue;
    }
    return false;
  }
  return true;
}

bool read_exact_until(int fd, std::uint8_t* data, std::size_t n,
                      std::chrono::steady_clock::time_point deadline) {
  std::size_t done = 0;
  while (done < n) {
    const ssize_t r = ::recv(fd, data + done, n - done, 0);
    if (r > 0) {
      done += static_cast<std::size_t>(r);
      continue;
    }
    if (r == 0) return false;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= deadline) return false;
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
      pollfd pfd{fd, POLLIN, 0};
      const int ready = ::poll(&pfd, 1, static_cast<int>(std::max<std::int64_t>(ms, 1)));
      if (ready < 0 && errno == EINTR) continue;
      if (ready <= 0) return false;
      continue;
    }
    return false;
  }
  return true;
}

struct UpstreamTarget {
  AddrPort addr;
  bool tcp = false;
};

constexpr std::uint16_t kEdnsDoBit = 0x8000;
constexpr std::uint16_t kEdnsUdpSize = 1232;
constexpr std::size_t kMaxDnssecCacheEntries = 4096;
constexpr std::chrono::seconds kMaxDnssecCacheTtl{60};

std::string_view as_view(const std::vector<std::uint8_t>& data) {
  return {reinterpret_cast<const char*>(data.data()), data.size()};
}

}

std::optional<std::string> validate_upstream_address(std::string_view raw) {
  if (raw.empty()) return "empty upstream address";
  std::string_view addr = raw;
  if (const auto scheme_end = raw.find("://"); scheme_end != std::string_view::npos) {
    const std::string_view scheme = raw.substr(0, scheme_end);
    if (scheme != "udp" && scheme != "dns" && scheme != "tcp") {
      return std::format("unsupported upstream scheme \"{}://\" (supported: plain address, udp://, "
                         "dns://, tcp://)",
                         scheme);
    }
    addr = raw.substr(scheme_end + 3);
  }
  if (addr.empty()) return "missing upstream host";
  if (AddrPort::parse(addr) || IpAddr::parse(addr)) return std::nullopt;
  if (addr.size() > 2 && addr.front() == '[' && addr.back() == ']' &&
      IpAddr::parse(addr.substr(1, addr.size() - 2))) {
    return std::nullopt;
  }
  const auto parsed = parse_upstream_addr(raw);
  if (!parsed) return "invalid upstream address";
  const std::string& host = parsed->host;
  if (host.empty() || host.front() == '.' || host.find("..") != std::string::npos) {
    return "invalid upstream host";
  }
  for (const char c : host) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '-' || c == '.' || c == '_';
    if (!ok) return "invalid upstream host";
  }
  return std::nullopt;
}

std::vector<std::uint8_t> refuse_query(std::string_view packet) {
  if (!dns::is_query(packet)) return {};
  return make_error_response(packet, kRcodeServFail);
}

dnsserve::Options make_listener_options(const Config& cfg) {
  dnsserve::Options options;
  options.logger = cfg.logger;
  if (cfg.queue_limit > 0) {
    options.udp_queue = static_cast<std::size_t>(cfg.queue_limit);
    options.queue_full_handler = refuse_query;
  }
  return options;
}

struct Service::Impl {
  Config cfg;
  mutable std::mutex mutex;
  std::atomic<bool> running{false};
  std::vector<AddrPort> bound_addrs;
  std::vector<AddrPort> bound_tcp_addrs;
  std::vector<UpstreamTarget> upstreams;
  std::atomic<std::size_t> load_balance_index{0};
  std::vector<AddrPort> bootstraps;
  std::vector<int> udp_fds;
  std::vector<int> tcp_fds;
  dnsserve::Listeners listeners;

  struct CacheEntry {
    std::vector<std::uint8_t> response;
    std::chrono::steady_clock::time_point expiry;
    std::chrono::steady_clock::time_point stored_at;
    bool dnssec_secure = false;
  };
  std::mutex cache_mutex;
  nine::detail::ByteLru<CacheEntry> responses;

  struct Bucket {
    std::chrono::steady_clock::time_point window{};
    int count = 0;
  };
  std::mutex rl_mutex;
  std::map<IpAddr, Bucket> rl_buckets;

  struct DnssecCacheEntry {
    std::vector<dns::Record> records;
    std::chrono::steady_clock::time_point expiry;
  };
  std::mutex dnssec_mutex;
  std::unordered_map<std::string, DnssecCacheEntry> dnssec_cache;
  std::vector<dnssec::TrustAnchor> trust_anchors;

  explicit Impl(Config c) : cfg(std::move(c)), listeners(make_listener_options(cfg)) {}

  void close_listeners() {
    for (auto* fds : {&udp_fds, &tcp_fds}) {
      for (const int fd : *fds) ::close(fd);
      fds->clear();
    }
    bound_addrs.clear();
    bound_tcp_addrs.clear();
  }

  void clear_cache() {
    {
      std::lock_guard lock(cache_mutex);
      responses.clear();
    }
    std::lock_guard lock(dnssec_mutex);
    dnssec_cache.clear();
  }

  Result<> load_trust_anchors() {
    trust_anchors.clear();
    if (!cfg.dnssec_enabled) return {};
    const auto& lines = cfg.dnssec_trust_anchors.empty() ? dnssec::builtin_root_anchors()
                                                         : cfg.dnssec_trust_anchors;
    for (const auto& line : lines) {
      auto anchor = dnssec::parse_trust_anchor(line);
      if (!anchor) return std::unexpected(anchor.error());
      trust_anchors.push_back(std::move(*anchor));
    }
    return {};
  }

  bool cache_get(const std::string& key, std::uint16_t id, std::vector<std::uint8_t>& out,
                 bool* dnssec_secure = nullptr) {
    std::unique_lock lock(cache_mutex);
    const auto* entry = responses.get(key);
    if (!entry) return false;
    const auto now = std::chrono::steady_clock::now();
    if (now >= entry->expiry) {
      responses.erase(key);
      return false;
    }
    out = entry->response;
    if (dnssec_secure) *dnssec_secure = entry->dnssec_secure;
    const auto stored_at = entry->stored_at;
    lock.unlock();
    const auto age = std::chrono::duration_cast<std::chrono::seconds>(now - stored_at).count();
    if (age > 0) {
      age_response_ttls(out, static_cast<std::uint32_t>(std::min<std::int64_t>(age, UINT32_MAX)));
    }
    if (out.size() >= 2) {
      out[0] = static_cast<std::uint8_t>(id >> 8);
      out[1] = static_cast<std::uint8_t>(id & 0xFF);
    }
    return true;
  }

  void cache_put(const std::string& key, const std::vector<std::uint8_t>& response,
                 std::chrono::seconds ttl, bool dnssec_secure = false) {
    if (!cfg.cache_enabled || cfg.cache_size <= 0 || ttl.count() <= 0) return;
    const auto budget = static_cast<std::size_t>(cfg.cache_size);
    if (response.size() > budget) return;
    CacheEntry entry{response, {}, {}, dnssec_secure};
    std::lock_guard lock(cache_mutex);
    entry.stored_at = std::chrono::steady_clock::now();
    entry.expiry = entry.stored_at + ttl;
    responses.put(key, std::move(entry), response.size(), budget);
  }

  bool allow_client(const IpAddr& client) {
    if (cfg.ratelimit <= 0) return true;
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock(rl_mutex);
    auto it = rl_buckets.find(client);
    if (it == rl_buckets.end()) {
      if (rl_buckets.size() > 10000) rl_buckets.clear();
      rl_buckets[client] = Bucket{now, 1};
      return true;
    }
    if (now - it->second.window >= std::chrono::seconds(1)) {
      it->second.window = now;
      it->second.count = 1;
      return true;
    }
    if (it->second.count >= cfg.ratelimit) return false;
    ++it->second.count;
    return true;
  }

  void resolve_upstreams() {
    upstreams.clear();
    bootstraps.clear();
    for (const auto& b : cfg.bootstrap_servers) {
      if (auto ap = parse_bootstrap_addr(b)) bootstraps.push_back(*ap);
    }
    for (const auto& raw : cfg.upstream_servers) {
      auto parsed = parse_upstream_addr(raw);
      if (!parsed) {
        cfg.logger.warn(
            "ignoring unsupported upstream",
            {{"upstream", raw}, {"supported", "plain address, udp://, dns://, tcp://"}});
        continue;
      }
      if (parsed->is_ip) {
        upstreams.push_back(UpstreamTarget{parsed->addr, parsed->tcp});
      } else {
        auto ip = resolve_hostname(parsed->host, bootstraps, cfg.upstream_timeout,
                                   cfg.bootstrap_prefer_ipv6);
        if (ip) {
          upstreams.push_back(UpstreamTarget{AddrPort{*ip, parsed->port}, parsed->tcp});
        } else {
          cfg.logger.warn("cannot resolve upstream host", {{"upstream", raw}});
        }
      }
    }
  }

  static std::vector<std::uint8_t> forward_tcp(const AddrPort& up,
                                               const std::vector<std::uint8_t>& query,
                                               std::chrono::steady_clock::time_point deadline) {
    const int fd = connect_tcp_nonblock(up, deadline);
    if (fd < 0) return {};
    std::vector<std::uint8_t> framed;
    framed.reserve(query.size() + 2);
    write_u16(framed, static_cast<std::uint16_t>(query.size()));
    framed.insert(framed.end(), query.begin(), query.end());
    std::vector<std::uint8_t> response;
    if (write_all_until(fd, framed.data(), framed.size(), deadline)) {
      std::uint8_t lenbuf[2]{};
      if (read_exact_until(fd, lenbuf, sizeof(lenbuf), deadline)) {
        const std::uint16_t len = read_u16(lenbuf);
        if (len >= 12) {
          response.resize(len);
          if (!read_exact_until(fd, response.data(), len, deadline)) response.clear();
        }
      }
    }
    ::close(fd);
    return response;
  }

  std::vector<std::uint8_t> forward_upstream(std::string_view packet) {
    if (upstreams.empty()) return make_error_response(packet, kRcodeServFail);

    const auto deadline = std::chrono::steady_clock::now() + cfg.upstream_timeout;
    struct Pending {
      int fd = -1;
      AddrPort addr;
    };
    std::vector<Pending> sockets;
    std::vector<AddrPort> tcp_targets;
    std::vector<std::uint8_t> query(packet.begin(), packet.end());
    if (query.size() >= 12) query[2] = static_cast<std::uint8_t>(query[2] | 0x01);
    const std::uint16_t client_id = read_u16(query.data());
    const auto upstream_id = random_id();
    if (!upstream_id) return make_error_response(packet, kRcodeServFail);
    query[0] = static_cast<std::uint8_t>(*upstream_id >> 8);
    query[1] = static_cast<std::uint8_t>(*upstream_id & 0xFF);
    const std::string_view sent(reinterpret_cast<const char*>(query.data()), query.size());
    const auto answers_query = [sent](const std::uint8_t* data, std::size_t n) {
      return dns::is_reply_to(sent, std::string_view(reinterpret_cast<const char*>(data), n));
    };

    const bool rotate = cfg.upstream_mode == UpstreamMode::load_balancing;
    const std::size_t start =
        rotate ? load_balance_index.fetch_add(1, std::memory_order_relaxed) % upstreams.size() : 0;
    const std::size_t limit = rotate ? 1 : upstreams.size();
    for (std::size_t i = 0; i < limit; ++i) {
      const auto& up = upstreams[(start + i) % upstreams.size()];
      if (up.tcp) {
        tcp_targets.push_back(up.addr);
        continue;
      }
      const int fd =
          ::socket(up.addr.addr.is_v6 ? AF_INET6 : AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
      if (fd < 0) continue;
      socklen_t len = 0;
      sockaddr_storage ss = up.addr.to_sockaddr(len);
      if (::connect(fd, reinterpret_cast<const sockaddr*>(&ss), len) != 0) {
        ::close(fd);
        continue;
      }
      if (::send(fd, query.data(), query.size(), 0) < 0) {
        ::close(fd);
        continue;
      }
      sockets.push_back(Pending{fd, up.addr});
    }

    std::vector<std::uint8_t> response;
    std::optional<AddrPort> udp_responder;
    // Keep the overall query deadline, reserving half for configured TCP fallbacks.
    const auto udp_deadline = tcp_targets.empty() ? deadline : deadline - cfg.upstream_timeout / 2;
    while (!sockets.empty()) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= udp_deadline) break;
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(udp_deadline - now).count();
      std::vector<pollfd> pfds;
      pfds.reserve(sockets.size());
      for (const auto& s : sockets) pfds.push_back(pollfd{s.fd, POLLIN, 0});
      const int ready =
          ::poll(pfds.data(), pfds.size(), static_cast<int>(std::max<std::int64_t>(ms, 1)));
      if (ready <= 0) break;
      bool got = false;
      for (std::size_t i = 0; i < pfds.size(); ++i) {
        if ((pfds[i].revents & POLLIN) == 0) continue;
        std::array<std::uint8_t, 65535> buf{};
        const ssize_t n = ::recv(pfds[i].fd, buf.data(), buf.size(), 0);
        if (n >= 12 && answers_query(buf.data(), static_cast<std::size_t>(n))) {
          response.assign(buf.begin(), buf.begin() + n);
          udp_responder = sockets[i].addr;
          got = true;
          break;
        }
      }
      if (got) break;
      std::vector<Pending> next;
      for (std::size_t i = 0; i < pfds.size(); ++i) {
        if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
          ::close(sockets[i].fd);
        } else {
          next.push_back(sockets[i]);
        }
      }
      sockets = std::move(next);
    }
    for (auto& s : sockets) ::close(s.fd);

    if (response.empty()) {
      for (const auto& target : tcp_targets) {
        response = forward_tcp(target, query, deadline);
        if (!response.empty() && answers_query(response.data(), response.size())) break;
        response.clear();
      }
    }
    if (!response.empty() && message_truncated(as_view(response)) && udp_responder) {
      const auto tcp_deadline = std::chrono::steady_clock::now() + cfg.upstream_timeout;
      auto tcp_response = forward_tcp(*udp_responder, query, tcp_deadline);
      if (!tcp_response.empty() && answers_query(tcp_response.data(), tcp_response.size())) {
        response = std::move(tcp_response);
      }
    }
    if (response.empty()) return make_error_response(packet, kRcodeServFail);
    response[0] = static_cast<std::uint8_t>(client_id >> 8);
    response[1] = static_cast<std::uint8_t>(client_id & 0xFF);
    return response;
  }

  dnssec::RecordFetch make_dnssec_fetch() {
    return [this](std::string_view name,
                  std::uint16_t type) -> std::optional<std::vector<dns::Record>> {
      std::string qname(name.empty() ? std::string(".") : std::string(name));
      std::string key = dns::Message::normalize_name(qname);
      for (char& c : key) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
      }
      key += "|" + std::to_string(type);
      {
        std::lock_guard lock(dnssec_mutex);
        auto it = dnssec_cache.find(key);
        if (it != dnssec_cache.end()) {
          if (std::chrono::steady_clock::now() < it->second.expiry) return it->second.records;
          dnssec_cache.erase(it);
        }
      }
      dns::Message query = dns::make_query(qname, type, 0);
      query.header.rd = true;
      query.edns = dns::Edns{kEdnsUdpSize, 0, 0, kEdnsDoBit, {}};
      auto wire_query = query.serialize();
      if (!wire_query) return std::nullopt;
      auto wire = forward_upstream(as_view(*wire_query));
      auto msg = dns::Message::parse(as_view(wire));
      if (!msg || (msg->rcode() != 0 && msg->rcode() != 3)) return std::nullopt;
      std::vector<dns::Record> records;
      records.insert(records.end(), msg->answers.begin(), msg->answers.end());
      records.insert(records.end(), msg->authorities.begin(), msg->authorities.end());
      {
        std::lock_guard lock(dnssec_mutex);
        if (dnssec_cache.size() >= kMaxDnssecCacheEntries) dnssec_cache.clear();
        auto ttl = kMaxDnssecCacheTtl;
        for (const auto& rec : records) {
          if (rec.ttl > 0 && rec.ttl < static_cast<std::uint32_t>(ttl.count())) {
            ttl = std::chrono::seconds(rec.ttl);
          }
        }
        dnssec_cache.emplace(key,
                             DnssecCacheEntry{records, std::chrono::steady_clock::now() + ttl});
      }
      return records;
    };
  }

  std::vector<std::uint8_t> upstream_packet(std::string_view packet, bool want_do) const {
    if (!want_do) return {packet.begin(), packet.end()};
    auto msg = dns::Message::parse(packet);
    if (!msg) return {packet.begin(), packet.end()};
    msg->header.rd = true;
    if (!msg->edns) msg->edns = dns::Edns{kEdnsUdpSize, 0, 0, 0, {}};
    msg->edns->flags = static_cast<std::uint16_t>(msg->edns->flags | kEdnsDoBit);
    if (msg->edns->udp_size < kEdnsUdpSize) msg->edns->udp_size = kEdnsUdpSize;
    auto wire = msg->serialize();
    return wire ? std::move(*wire) : std::vector<std::uint8_t>{packet.begin(), packet.end()};
  }

  static std::vector<std::uint8_t>
  render_dnssec_response(const std::vector<std::uint8_t>& canonical, bool secure, bool client_do,
                         bool client_cd, std::uint16_t id) {
    auto msg = dns::Message::parse(as_view(canonical));
    if (!msg) return canonical;
    msg->header.id = id;
    msg->header.cd = client_cd;
    msg->header.ad = secure && client_do && !client_cd;
    if (!client_do) {
      const auto strip_rrsigs = [](std::vector<dns::Record>& records) {
        std::erase_if(records, [](const dns::Record& rec) {
          return rec.type == static_cast<std::uint16_t>(dns::Type::RRSIG);
        });
      };
      strip_rrsigs(msg->answers);
      strip_rrsigs(msg->authorities);
      strip_rrsigs(msg->additionals);
      msg->edns.reset();
    } else if (!msg->edns) {
      msg->edns = dns::Edns{kEdnsUdpSize, 0, 0, kEdnsDoBit, {}};
    }
    auto wire = msg->serialize();
    return wire ? std::move(*wire) : canonical;
  }

  std::vector<std::uint8_t> handle_query(std::string_view packet, const IpAddr& client) {
    if (!dns::is_query(packet)) return {};
    auto q = parse_question(packet);
    if (!q) return make_error_response(packet, kRcodeFormErr);
    if (cfg.refuse_any && q->qtype == kTypeANY) {
      return make_error_response(packet, kRcodeRefused);
    }
    if (!allow_client(client)) return make_error_response(packet, kRcodeRefused);
    bool client_do = false;
    bool client_cd = false;
    if (cfg.dnssec_enabled) {
      client_cd = packet.size() >= 4 && (static_cast<std::uint8_t>(packet[3]) & 0x10) != 0;
      if (auto req = dns::Message::parse(packet); req && req->edns) {
        client_do = (req->edns->flags & kEdnsDoBit) != 0;
        client_cd = req->header.cd;
      }
    }
    const bool validate = cfg.dnssec_enabled && !client_cd;
    const bool use_cache = cfg.cache_enabled && cfg.cache_size > 0 && !client_cd;
    std::string cache_key;
    if (use_cache) {
      cache_key = question_cache_key(packet, *q);
      std::vector<std::uint8_t> cached;
      bool cached_secure = false;
      if (cache_get(cache_key, q->id, cached, &cached_secure)) {
        if (!cfg.dnssec_enabled) return cached;
        return render_dnssec_response(cached, cached_secure, client_do, client_cd, q->id);
      }
    }
    auto up_packet = upstream_packet(packet, validate);
    auto resp = forward_upstream(as_view(up_packet));
    bool dnssec_secure = false;
    if (validate) {
      auto msg = dns::Message::parse(as_view(resp));
      if (!msg) return make_error_response(packet, kRcodeServFail);
      const auto status = dnssec::validate_from_anchor(*msg, trust_anchors, make_dnssec_fetch());
      if (status == dnssec::Validation::bogus) {
        return make_error_response(packet, kRcodeServFail);
      }
      dnssec_secure = status == dnssec::Validation::secure;
    }
    bool synthesized = false;
    if (cfg.use_dns64 && q->qtype == kTypeAAAA && !cfg.dns64_prefixes.empty()) {
      auto v6_records = parse_answer_records(
          std::string_view(reinterpret_cast<const char*>(resp.data()), resp.size()), kTypeAAAA);
      if (v6_records.empty()) {
        auto a_query = make_query_with_qtype(as_view(up_packet), kTypeA);
        auto a_resp = forward_upstream(
            std::string_view(reinterpret_cast<const char*>(a_query.data()), a_query.size()));
        if (validate) {
          auto a_msg = dns::Message::parse(as_view(a_resp));
          if (!a_msg) return make_error_response(packet, kRcodeServFail);
          const auto a_status =
              dnssec::validate_from_anchor(*a_msg, trust_anchors, make_dnssec_fetch());
          if (a_status == dnssec::Validation::bogus) {
            return make_error_response(packet, kRcodeServFail);
          }
        }
        auto synth = synthesize_dns64(
            packet, std::string_view(reinterpret_cast<const char*>(a_resp.data()), a_resp.size()),
            cfg.dns64_prefixes.front());
        if (!synth.empty()) {
          resp = std::move(synth);
          synthesized = true;
        }
      }
    }
    if (use_cache && !message_truncated(as_view(resp))) {
      const auto ttl = response_min_ttl(
          std::string_view(reinterpret_cast<const char*>(resp.data()), resp.size()));
      if (ttl.count() > 0) {
        cache_put(cache_key, resp, ttl, validate && dnssec_secure && !synthesized);
      }
    }
    if (synthesized || !cfg.dnssec_enabled) return resp;
    return render_dnssec_response(resp, dnssec_secure, client_do, client_cd, q->id);
  }
};

Service::Service(Config config) : impl_(std::make_unique<Impl>(std::move(config))) {}
Service::~Service() {
  if (impl_ && impl_->running.load()) {
    (void)shutdown();
  }
}

Result<> Service::start() {
  auto& im = *impl_;
  std::lock_guard lock(im.mutex);
  if (im.running.load()) return {};
  if (auto res = im.load_trust_anchors(); !res) return res;
  im.resolve_upstreams();
  im.clear_cache();
  {
    std::lock_guard rl_lock(im.rl_mutex);
    im.rl_buckets.clear();
  }
  im.udp_fds.clear();
  im.tcp_fds.clear();
  im.bound_addrs.clear();
  im.bound_tcp_addrs.clear();
  const auto listen_error = [&im](std::string_view transport, const AddrPort& addr) {
    const int err = errno;
    im.close_listeners();
    return std::unexpected(
        std::format("listening {} on {}: {}", transport, addr.to_string(), std::strerror(err)));
  };
  for (const auto& addr : im.cfg.addresses) {
    const int ufd = bind_socket(addr, false);
    if (ufd < 0) return listen_error("udp", addr);
    im.udp_fds.push_back(ufd);
    im.bound_addrs.push_back(socket_addr(ufd));
    const int tfd = bind_socket(addr, true);
    if (tfd < 0) return listen_error("tcp", addr);
    im.tcp_fds.push_back(tfd);
    im.bound_tcp_addrs.push_back(socket_addr(tfd));
  }
  im.running.store(true);
  const dnsserve::Handler handler = [&im](std::string_view packet, const IpAddr& client) {
    return im.handle_query(packet, client);
  };
  const dnsserve::Handler stream_handler =
      im.cfg.queue_limit > 0
          ? dnsserve::limit_concurrent(handler, static_cast<std::size_t>(im.cfg.queue_limit),
                                       refuse_query)
          : handler;
  for (int fd : im.udp_fds) im.listeners.add_udp(fd, handler);
  for (int fd : im.tcp_fds) im.listeners.add_tcp(fd, stream_handler);
  return {};
}

Result<> Service::shutdown() {
  auto& im = *impl_;
  {
    std::lock_guard lock(im.mutex);
    if (!im.running.load()) return {};
    im.running.store(false);
  }
  im.listeners.stop();
  {
    std::lock_guard lock(im.mutex);
    im.close_listeners();
  }
  return {};
}

Config Service::config() const {
  auto& im = *impl_;
  std::lock_guard lock(im.mutex);
  Config out = im.cfg;
  if (im.running.load() && !im.bound_addrs.empty()) {
    out.addresses = im.bound_addrs;
  }
  return out;
}

std::vector<std::uint8_t> Service::resolve_packet(std::string_view packet, const IpAddr& client) {
  return impl_->handle_query(packet, client);
}

}
