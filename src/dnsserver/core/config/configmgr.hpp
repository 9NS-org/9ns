#pragma once

#include <chrono>
#include <memory>
#include <mutex>
#include <string>

#include "config/config.hpp"
#include "core/log.hpp"
#include "core/service.hpp"
#include "service/dnssvc.hpp"

namespace nine::configmgr {

struct ManagerConfig {
  Logger base_logger;
  Logger logger;
  std::chrono::system_clock::time_point start{};
  std::string file_name;
};

class Manager final {
 public:
  explicit Manager(ManagerConfig config);
  ~Manager();

  Manager(const Manager&) = delete;
  Manager& operator=(const Manager&) = delete;

  static Result<std::unique_ptr<Manager>> create(ManagerConfig config);
  static Result<> validate_file(const std::string& file_name);

  ServiceWithConfigPtr<dnssvc::Config> dns();
  Result<> update_dns(const dnssvc::Config& c);
  Result<> restart_dns(const dnssvc::Config& c);

  Config current_config() const;

 private:
  Result<> assemble();
  Result<> update_dns_locked(const dnssvc::Config& c);
  Result<> write();
  void update_current_dns(const dnssvc::Config& c);
  Result<> replace_dns(const dnssvc::Config& c, bool live);

  ManagerConfig init_;
  mutable std::mutex mutex_;
  Config current_;
  ServiceWithConfigPtr<dnssvc::Config> dns_;
};

}
