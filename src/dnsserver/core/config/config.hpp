#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "config/schema.hpp"
#include "core/json.hpp"
#include "core/net.hpp"
#include "core/service.hpp"
#include "service/dnssvc.hpp"

namespace nine::configmgr {

struct DnsConfig {
  dnssvc::UpstreamMode upstream_mode = dnssvc::UpstreamMode::parallel;
  std::vector<AddrPort> addresses;
  std::vector<std::string> bootstrap_dns;
  std::vector<std::string> upstream_dns;
  std::vector<Prefix> dns64_prefixes;
  std::chrono::nanoseconds upstream_timeout = std::chrono::seconds(1);
  std::int64_t ratelimit = 0;
  std::int64_t cache_size = 0;
  std::int64_t queue_limit = 0;
  std::vector<std::string> dnssec_trust_anchors;
  bool dnssec = false;
  bool bootstrap_prefer_ipv6 = false;
  bool refuse_any = false;
  bool use_dns64 = false;
};

struct LogConfig {
  bool verbose = false;
};

struct Config {
  DnsConfig dns;
  LogConfig log;
  std::int64_t schema_version = 0;

  Result<> validate() const;
};

std::chrono::nanoseconds parse_duration(std::string_view s);
std::string format_duration(std::chrono::nanoseconds d);

Json parse_yaml(std::string_view text);
Result<Config> config_from_json(const Json& j);
Json config_to_json(const Config& c);
std::string dump_yaml(const Config& c);

Result<Config> read_config_file(const std::string& path);
Result<> write_config_file(const std::string& path, const Config& c);

}
