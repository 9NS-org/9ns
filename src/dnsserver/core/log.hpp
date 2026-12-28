#pragma once

#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

#include "core/service.hpp"

namespace nine {

enum class LogLevel { debug, info, warn, error };

class Logger {
 public:
  struct State {
    std::mutex mutex;
    std::ostream* out = nullptr;
    std::function<void(std::string_view)> sink;
    LogLevel level = LogLevel::info;
    std::string prefix;
  };

  Logger() : state_(std::make_shared<State>()) {}
  explicit Logger(std::shared_ptr<State> state) : state_(std::move(state)) {}

  static Logger create(std::ostream& out, LogLevel level = LogLevel::info);
  static Logger create_with_sink(std::function<void(std::string_view)> sink,
                                 LogLevel level = LogLevel::info);
  static Result<Logger> create_for_destination(std::string_view destination,
                                                LogLevel level = LogLevel::info,
                                                std::string_view service_name = "9ns");
  static Logger discard() { return Logger{}; }

  [[nodiscard]] Logger with(std::string_view prefix) const;
  [[nodiscard]] Logger with_prefix(std::string_view key, std::string_view value) const;

  void log(LogLevel level, std::string_view msg,
           std::initializer_list<std::pair<std::string_view, std::string>> fields = {}) const;

  void debug(std::string_view msg,
             std::initializer_list<std::pair<std::string_view, std::string>> fields = {}) const {
    log(LogLevel::debug, msg, fields);
  }
  void info(std::string_view msg,
            std::initializer_list<std::pair<std::string_view, std::string>> fields = {}) const {
    log(LogLevel::info, msg, fields);
  }
  void warn(std::string_view msg,
            std::initializer_list<std::pair<std::string_view, std::string>> fields = {}) const {
    log(LogLevel::warn, msg, fields);
  }
  void error(std::string_view msg,
             std::initializer_list<std::pair<std::string_view, std::string>> fields = {}) const {
    log(LogLevel::error, msg, fields);
  }

 private:
  std::shared_ptr<State> state_;
};

}
