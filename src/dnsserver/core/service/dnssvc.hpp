#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/log.hpp"
#include "core/net.hpp"
#include "core/service.hpp"

namespace nine::dnssvc {

enum class UpstreamMode { fastest, load_balancing, parallel };

std::string to_string(UpstreamMode mode);
std::optional<UpstreamMode> parse_upstream_mode(std::string_view s);

std::optional<std::string> validate_upstream_address(std::string_view raw);

struct Config {
  Logger logger;
  UpstreamMode upstream_mode = UpstreamMode::parallel;
  std::vector<AddrPort> addresses;
  std::vector<std::string> bootstrap_servers;
  std::vector<std::string> upstream_servers;
  std::vector<Prefix> dns64_prefixes;
  std::chrono::nanoseconds upstream_timeout = std::chrono::seconds(1);
  std::int64_t cache_size = 0;
  std::int64_t ratelimit = 0;
  std::int64_t queue_limit = 0;
  std::vector<std::string> dnssec_trust_anchors;
  bool bootstrap_prefer_ipv6 = false;
  bool cache_enabled = false;
  bool dnssec_enabled = false;
  bool refuse_any = false;
  bool use_dns64 = false;
};

class Resolver {
 public:
  virtual ~Resolver() = default;
  virtual std::vector<std::uint8_t> resolve_packet(std::string_view packet,
                                                   const IpAddr& client) = 0;
};

class Service final : public ServiceWithConfig<Config>, public Resolver {
 public:
  explicit Service(Config config);
  ~Service() override;

  Service(const Service&) = delete;
  Service& operator=(const Service&) = delete;

  Result<> start() override;
  Result<> shutdown() override;
  Config config() const override;
  std::vector<std::uint8_t> resolve_packet(std::string_view packet, const IpAddr& client) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}
