#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "config/configmgr.hpp"
#include "core/log.hpp"
#include "core/service.hpp"

namespace nine::ctlsvc {

inline constexpr std::size_t kMaxRequestBytes = 1024 * 1024;
inline constexpr std::size_t kMaxResponseBytes = 4 * 1024 * 1024;

struct Config {
  Logger logger;
  std::string socket_path;
  configmgr::Manager* manager = nullptr;
  std::chrono::system_clock::time_point start{};
};

std::string socket_path_for_config(const std::string& config_file);

std::string handle_request(configmgr::Manager& manager, std::string_view request_json,
                            std::chrono::system_clock::time_point start);

Result<std::string> make_request(std::string_view op, std::string_view body_json);

Result<std::string> request(std::string_view socket_path, std::string_view request_line);

class Service final : public ServiceWithConfig<Config> {
 public:
  explicit Service(Config config);
  ~Service() override;

  Service(const Service&) = delete;
  Service& operator=(const Service&) = delete;

  Result<> start() override;
  Result<> shutdown() override;
  Config config() const override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nine::ctlsvc
