#include "core/net.hpp"

#include <arpa/inet.h>
#include <charconv>
#include <cstring>
#include <format>
#include <stdexcept>
#include <vector>

namespace nine {

namespace {

constexpr int base10 = 10;

std::optional<std::uint16_t> parse_port(std::string_view s) {
  if (s.empty()) {
    return std::nullopt;
  }
  std::uint32_t value = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value, base10);
  if (ec != std::errc{} || ptr != s.data() + s.size() || value > 65535) {
    return std::nullopt;
  }
  return static_cast<std::uint16_t>(value);
}

}

std::optional<IpAddr> IpAddr::parse(std::string_view s) {
  if (s.empty()) {
    return std::nullopt;
  }
  std::string_view host = s;
  std::string zone;
  if (const auto pct = s.find('%'); pct != std::string_view::npos) {
    if (pct == 0 || pct + 1 == s.size()) return std::nullopt;
    host = s.substr(0, pct);
    zone = std::string(s.substr(pct + 1));
    if (host.find(':') == std::string_view::npos) return std::nullopt;
  }
  std::string input{host};
  IpAddr out;
  if (input.find(':') != std::string::npos) {
    if (inet_pton(AF_INET6, input.c_str(), out.bytes.data()) != 1) {
      return std::nullopt;
    }
    out.is_v6 = true;
  } else {
    if (inet_pton(AF_INET, input.c_str(), out.bytes.data()) != 1) {
      return std::nullopt;
    }
    out.is_v6 = false;
  }
  out.zone = std::move(zone);
  out.valid = true;
  return out;
}

std::string IpAddr::to_string() const {
  if (!valid) {
    return {};
  }
  char buf[INET6_ADDRSTRLEN]{};
  const int af = is_v6 ? AF_INET6 : AF_INET;
  if (inet_ntop(af, bytes.data(), buf, sizeof(buf)) == nullptr) {
    return {};
  }
  std::string out{buf};
  if (!zone.empty()) {
    out.push_back('%');
    out += zone;
  }
  return out;
}

bool IpAddr::is_loopback() const noexcept {
  if (!valid) return false;
  if (!is_v6) return bytes[0] == 127;
  if (bytes[10] == 0xff && bytes[11] == 0xff) {
    for (std::size_t i = 0; i < 10; ++i) {
      if (bytes[i] != 0) return false;
    }
    return bytes[12] == 127;
  }
  for (std::size_t i = 0; i < 15; ++i) {
    if (bytes[i] != 0) return false;
  }
  return bytes[15] == 1;
}

namespace {

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::optional<std::uint8_t> hex_byte(std::string_view s) {
  if (s.size() != 2) return std::nullopt;
  const int hi = hex_digit(s[0]);
  const int lo = hex_digit(s[1]);
  if (hi < 0 || lo < 0) return std::nullopt;
  return static_cast<std::uint8_t>((hi << 4) | lo);
}

}

std::optional<MacAddr> MacAddr::parse(std::string_view s) {
  MacAddr out;
  if (s.empty()) return std::nullopt;

  if (s.find_first_of(":-.") == std::string_view::npos) {
    if (s.size() != 12 && s.size() != 16 && s.size() != 40) return std::nullopt;
    out.len = static_cast<std::uint8_t>(s.size() / 2);
    for (std::size_t i = 0; i < out.len; ++i) {
      auto b = hex_byte(s.substr(i * 2, 2));
      if (!b) return std::nullopt;
      out.bytes[i] = *b;
    }
    return out;
  }

  if (s.find('.') != std::string_view::npos) {
    std::vector<std::string_view> groups;
    std::size_t pos = 0;
    while (pos <= s.size()) {
      const auto dot = s.find('.', pos);
      groups.push_back(
          s.substr(pos, dot == std::string_view::npos ? std::string_view::npos : dot - pos));
      if (dot == std::string_view::npos) break;
      pos = dot + 1;
    }
    if (groups.size() != 3 && groups.size() != 4 && groups.size() != 10) return std::nullopt;
    for (std::size_t g = 0; g < groups.size(); ++g) {
      if (groups[g].size() != 4) return std::nullopt;
      for (std::size_t j = 0; j < 2; ++j) {
        auto b = hex_byte(groups[g].substr(j * 2, 2));
        if (!b) return std::nullopt;
        out.bytes[g * 2 + j] = *b;
      }
    }
    out.len = static_cast<std::uint8_t>(groups.size() * 2);
    return out;
  }

  if (s.find(':') != std::string_view::npos && s.find('-') != std::string_view::npos) {
    return std::nullopt;
  }
  const char sep = s.find(':') != std::string_view::npos ? ':' : '-';
  std::vector<std::string_view> groups;
  std::size_t pos = 0;
  while (pos <= s.size()) {
    const auto p = s.find(sep, pos);
    groups.push_back(s.substr(pos, p == std::string_view::npos ? std::string_view::npos : p - pos));
    if (p == std::string_view::npos) break;
    pos = p + 1;
  }
  if (groups.size() != 6 && groups.size() != 8 && groups.size() != 20) return std::nullopt;
  for (std::size_t i = 0; i < groups.size(); ++i) {
    auto b = hex_byte(groups[i]);
    if (!b) return std::nullopt;
    out.bytes[i] = *b;
  }
  out.len = static_cast<std::uint8_t>(groups.size());
  return out;
}

std::string MacAddr::to_string() const {
  static constexpr char kHex[] = "0123456789abcdef";
  if (!valid()) return {};
  std::string out;
  out.reserve(static_cast<std::size_t>(len) * 3);
  for (std::size_t i = 0; i < len; ++i) {
    if (i != 0) out.push_back(':');
    out.push_back(kHex[bytes[i] >> 4]);
    out.push_back(kHex[bytes[i] & 0x0f]);
  }
  return out;
}

std::optional<AddrPort> AddrPort::parse(std::string_view s) {
  if (s.empty()) {
    return std::nullopt;
  }
  std::string_view host;
  std::string_view port;
  if (s.front() == '[') {
    const auto close = s.find(']');
    if (close == std::string_view::npos || close + 1 >= s.size() || s[close + 1] != ':') {
      return std::nullopt;
    }
    host = s.substr(1, close - 1);
    port = s.substr(close + 2);
  } else {
    const auto colon = s.rfind(':');
    if (colon == std::string_view::npos) {
      return std::nullopt;
    }
    host = s.substr(0, colon);
    port = s.substr(colon + 1);
  }
  auto ip = IpAddr::parse(host);
  auto p = parse_port(port);
  if (!ip || !p) {
    return std::nullopt;
  }
  return AddrPort{*ip, *p};
}

std::string AddrPort::to_string() const {
  if (!valid()) {
    return {};
  }
  if (addr.is_v6) {
    return std::format("[{}]:{}", addr.to_string(), port);
  }
  return std::format("{}:{}", addr.to_string(), port);
}

sockaddr_storage AddrPort::to_sockaddr(socklen_t& len) const {
  sockaddr_storage ss{};
  if (addr.is_v6) {
    auto* sa = reinterpret_cast<sockaddr_in6*>(&ss);
    sa->sin6_family = AF_INET6;
    sa->sin6_port = htons(port);
    std::memcpy(&sa->sin6_addr, addr.bytes.data(), 16);
    len = sizeof(sockaddr_in6);
  } else {
    auto* sa = reinterpret_cast<sockaddr_in*>(&ss);
    sa->sin_family = AF_INET;
    sa->sin_port = htons(port);
    std::memcpy(&sa->sin_addr, addr.bytes.data(), 4);
    len = sizeof(sockaddr_in);
  }
  return ss;
}

AddrPort AddrPort::from_sockaddr(const sockaddr* sa, socklen_t len) {
  AddrPort out;
  if (sa == nullptr) {
    return out;
  }
  if (sa->sa_family == AF_INET && len >= sizeof(sockaddr_in)) {
    const auto* in = reinterpret_cast<const sockaddr_in*>(sa);
    std::memcpy(out.addr.bytes.data(), &in->sin_addr, 4);
    out.addr.is_v6 = false;
    out.addr.valid = true;
    out.port = ntohs(in->sin_port);
  } else if (sa->sa_family == AF_INET6 && len >= sizeof(sockaddr_in6)) {
    const auto* in6 = reinterpret_cast<const sockaddr_in6*>(sa);
    std::memcpy(out.addr.bytes.data(), &in6->sin6_addr, 16);
    out.addr.is_v6 = true;
    out.addr.valid = true;
    out.port = ntohs(in6->sin6_port);
  }
  return out;
}

std::optional<Prefix> Prefix::parse(std::string_view s) {
  const auto slash = s.find('/');
  if (slash == std::string_view::npos) {
    return std::nullopt;
  }
  auto ip = IpAddr::parse(s.substr(0, slash));
  if (!ip) {
    return std::nullopt;
  }
  const auto bitsStr = s.substr(slash + 1);
  unsigned bits = 0;
  auto [ptr, ec] = std::from_chars(bitsStr.data(), bitsStr.data() + bitsStr.size(), bits, base10);
  const unsigned maxBits = ip->is_v6 ? 128U : 32U;
  if (ec != std::errc{} || ptr != bitsStr.data() + bitsStr.size() || bits > maxBits) {
    return std::nullopt;
  }
  return Prefix{*ip, static_cast<std::uint8_t>(bits)};
}

std::string Prefix::to_string() const {
  if (!addr.valid) {
    return {};
  }
  return std::format("{}/{}", addr.to_string(), static_cast<unsigned>(bits));
}

bool Prefix::contains(const IpAddr& ip) const noexcept {
  if (!addr.valid || !ip.valid || addr.is_v6 != ip.is_v6) {
    return false;
  }
  const unsigned max_bits = addr.is_v6 ? 128U : 32U;
  if (bits > max_bits) {
    return false;
  }
  const std::size_t full_bytes = static_cast<std::size_t>(bits / 8U);
  for (std::size_t i = 0; i < full_bytes; ++i) {
    if (addr.bytes[i] != ip.bytes[i]) {
      return false;
    }
  }
  const unsigned rem = bits % 8U;
  if (rem == 0) {
    return true;
  }
  const auto mask = static_cast<std::uint8_t>(0xffU << (8U - rem));
  return (addr.bytes[full_bytes] & mask) == (ip.bytes[full_bytes] & mask);
}

}
