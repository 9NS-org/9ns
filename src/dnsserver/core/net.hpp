#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <sys/socket.h>

namespace nine {

struct IpAddr {
  std::array<std::uint8_t, 16> bytes{};
  std::string zone;
  bool is_v6 = false;
  bool valid = false;

  static std::optional<IpAddr> parse(std::string_view s);
  [[nodiscard]] std::string to_string() const;
  [[nodiscard]] const void* data() const noexcept { return bytes.data(); }
  [[nodiscard]] int family() const noexcept { return is_v6 ? AF_INET6 : AF_INET; }
  [[nodiscard]] bool is_loopback() const noexcept;
  friend auto operator<=>(const IpAddr&, const IpAddr&) = default;
};

struct MacAddr {
  static constexpr std::size_t kMaxLen = 20;
  std::array<std::uint8_t, kMaxLen> bytes{};
  std::uint8_t len = 0;

  static std::optional<MacAddr> parse(std::string_view s);
  [[nodiscard]] std::string to_string() const;
  [[nodiscard]] bool valid() const noexcept { return len == 6 || len == 8 || len == 20; }
  friend auto operator<=>(const MacAddr&, const MacAddr&) = default;
};

struct AddrPort {
  IpAddr addr;
  std::uint16_t port = 0;

  static std::optional<AddrPort> parse(std::string_view s);
  [[nodiscard]] bool valid() const noexcept { return addr.valid; }
  [[nodiscard]] std::string to_string() const;
  [[nodiscard]] sockaddr_storage to_sockaddr(socklen_t& len) const;
  static AddrPort from_sockaddr(const sockaddr* sa, socklen_t len);
  friend auto operator<=>(const AddrPort&, const AddrPort&) = default;
};

struct Prefix {
  IpAddr addr;
  std::uint8_t bits = 0;

  static std::optional<Prefix> parse(std::string_view s);
  [[nodiscard]] bool contains(const IpAddr& ip) const noexcept;
  [[nodiscard]] std::string to_string() const;
  friend auto operator<=>(const Prefix&, const Prefix&) = default;
};

}
