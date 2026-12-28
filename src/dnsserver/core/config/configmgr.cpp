#include "config/configmgr.hpp"

#include <format>

namespace nine::configmgr {

Manager::Manager(ManagerConfig config) : init_(std::move(config)) {
  init_.base_logger = init_.base_logger.with("nine");
}

Manager::~Manager() {
  if (dns_) (void)dns_->shutdown();
}

Result<std::unique_ptr<Manager>> Manager::create(ManagerConfig config) {
  auto conf = read_config_file(config.file_name);
  if (!conf) return std::unexpected(conf.error());
  auto valid = conf->validate();
  if (!valid) return std::unexpected(std::format("validating config: {}", valid.error()));
  auto mgr = std::make_unique<Manager>(std::move(config));
  mgr->current_ = std::move(*conf);
  auto res = mgr->assemble();
  if (!res) return std::unexpected(std::format("creating config manager: {}", res.error()));
  return mgr;
}

Result<> Manager::validate_file(const std::string& file_name) {
  auto conf = read_config_file(file_name);
  if (!conf) return std::unexpected(conf.error());
  auto valid = conf->validate();
  if (!valid) return std::unexpected(std::format("validating config: {}", valid.error()));
  return {};
}

Result<> Manager::assemble() {
  dnssvc::Config dns_conf;
  dns_conf.logger = init_.base_logger.with("dnssvc");
  dns_conf.upstream_mode = current_.dns.upstream_mode;
  dns_conf.addresses = current_.dns.addresses;
  dns_conf.bootstrap_servers = current_.dns.bootstrap_dns;
  dns_conf.upstream_servers = current_.dns.upstream_dns;
  dns_conf.dns64_prefixes = current_.dns.dns64_prefixes;
  dns_conf.upstream_timeout = current_.dns.upstream_timeout;
  dns_conf.cache_size = current_.dns.cache_size;
  dns_conf.ratelimit = current_.dns.ratelimit;
  dns_conf.queue_limit = current_.dns.queue_limit;
  dns_conf.dnssec_enabled = current_.dns.dnssec;
  dns_conf.dnssec_trust_anchors = current_.dns.dnssec_trust_anchors;
  dns_conf.bootstrap_prefer_ipv6 = current_.dns.bootstrap_prefer_ipv6;
  dns_conf.cache_enabled = current_.dns.cache_size > 0;
  dns_conf.refuse_any = current_.dns.refuse_any;
  dns_conf.use_dns64 = current_.dns.use_dns64;
  auto res = update_dns_locked(dns_conf);
  if (!res) return std::unexpected(std::format("assembling dnssvc: {}", res.error()));
  return {};
}

Result<> Manager::write() {
  auto res = write_config_file(init_.file_name, current_);
  if (!res) return std::unexpected(std::format("writing: {}", res.error()));
  init_.logger.info("config file written", {{"path", init_.file_name}});
  return {};
}

ServiceWithConfigPtr<dnssvc::Config> Manager::dns() {
  std::lock_guard lock(mutex_);
  return dns_;
}

Result<> Manager::update_dns_locked(const dnssvc::Config& c) {
  if (dns_) {
    auto prev_res = dns_->shutdown();
    if (!prev_res)
      return std::unexpected(std::format("shutting down dns svc: {}", prev_res.error()));
  }
  dns_ = std::make_shared<dnssvc::Service>(c);
  return {};
}

void Manager::update_current_dns(const dnssvc::Config& c) {
  current_.dns.addresses = c.addresses;
  current_.dns.upstream_mode = c.upstream_mode;
  current_.dns.bootstrap_dns = c.bootstrap_servers;
  current_.dns.upstream_dns = c.upstream_servers;
  current_.dns.dns64_prefixes = c.dns64_prefixes;
  current_.dns.upstream_timeout = c.upstream_timeout;
  current_.dns.ratelimit = c.ratelimit;
  current_.dns.queue_limit = c.queue_limit;
  current_.dns.dnssec = c.dnssec_enabled;
  current_.dns.dnssec_trust_anchors = c.dnssec_trust_anchors;
  current_.dns.cache_size = c.cache_size;
  current_.dns.bootstrap_prefer_ipv6 = c.bootstrap_prefer_ipv6;
  current_.dns.refuse_any = c.refuse_any;
  current_.dns.use_dns64 = c.use_dns64;
}

Result<> Manager::update_dns(const dnssvc::Config& c) {
  return replace_dns(c, false);
}

Result<> Manager::restart_dns(const dnssvc::Config& c) {
  return replace_dns(c, true);
}

Result<> Manager::replace_dns(const dnssvc::Config& c, bool live) {
  auto candidate = std::make_shared<dnssvc::Service>(c);
  std::lock_guard lock(mutex_);
  auto previous = current_.dns;
  update_current_dns(c);
  auto result = current_.validate();
  if (!result) {
    current_.dns = std::move(previous);
    return result;
  }
  if (live) {
    result = dns_->shutdown();
    if (result) result = candidate->start();
  }
  if (result) result = write();
  if (!result) {
    current_.dns = std::move(previous);
    if (live) {
      (void)candidate->shutdown();
      if (auto restored = dns_->start(); !restored)
        return std::unexpected(
            std::format("{}; DNS rollback failed: {}", result.error(), restored.error()));
    }
    return result;
  }
  dns_ = std::move(candidate);
  return {};
}

Config Manager::current_config() const {
  std::lock_guard lock(mutex_);
  return current_;
}

}
