#pragma once

#include <expected>
#include <memory>
#include <string>

namespace nine {

using Error = std::string;
template <typename T = void>
using Result = std::expected<T, Error>;

class Service {
 public:
  virtual ~Service() = default;
  virtual Result<> start() = 0;
  virtual Result<> shutdown() = 0;
};

template <typename Config>
class ServiceWithConfig : public Service {
 public:
  virtual Config config() const = 0;
};

template <typename Config>
using ServiceWithConfigPtr = std::shared_ptr<ServiceWithConfig<Config>>;

}
