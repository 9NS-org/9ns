#include "core/log.hpp"

#include <fcntl.h>
#include <syslog.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <format>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace nine {

namespace {

std::function<void(std::string_view)> new_syslog_sink(std::string_view service_name) {
  std::string ident(service_name);
  ::openlog(ident.c_str(), LOG_PID, LOG_USER);
  return [](std::string_view msg) {
    const std::string s(msg);
    std::size_t end = s.size();
    while (end > 0 && (s[end - 1] == '\n' || s[end - 1] == '\r')) --end;
    ::syslog(LOG_NOTICE, "%.*s", static_cast<int>(end), s.data());
  };
}

Result<std::function<void(std::string_view)>> new_file_sink(const std::string& path) {
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  if (fd < 0) {
    return std::unexpected(std::format("opening log file {}: {}", path, std::strerror(errno)));
  }
  auto handle = std::shared_ptr<int>(new int(fd), [](int* p) {
    if (p != nullptr) {
      if (*p >= 0) ::close(*p);
      delete p;
    }
  });
  return std::function<void(std::string_view)>([handle](std::string_view msg) {
    const int out = *handle;
    if (out < 0) return;
    std::string_view rest = msg;
    while (!rest.empty()) {
      const ssize_t n = ::write(out, rest.data(), rest.size());
      if (n <= 0) break;
      rest.remove_prefix(static_cast<std::size_t>(n));
    }
  });
}

}  // namespace

Logger Logger::create(std::ostream& out, LogLevel level) {
  auto state = std::make_shared<State>();
  state->out = &out;
  state->level = level;
  return Logger(std::move(state));
}

Logger Logger::create_with_sink(std::function<void(std::string_view)> sink, LogLevel level) {
  auto state = std::make_shared<State>();
  state->sink = std::move(sink);
  state->level = level;
  return Logger(std::move(state));
}

Result<Logger> Logger::create_for_destination(std::string_view destination, LogLevel level,
                                              std::string_view service_name) {
  if (destination.empty() || destination == "stdout") {
    return Logger::create(std::cout, level);
  }
  if (destination == "stderr") {
    return Logger::create(std::cerr, level);
  }
  if (destination == "syslog") {
    return Logger::create_with_sink(new_syslog_sink(service_name), level);
  }
  auto sink = new_file_sink(std::string(destination));
  if (!sink) return std::unexpected(sink.error());
  return Logger::create_with_sink(std::move(*sink), level);
}

Logger Logger::with(std::string_view prefix) const {
  auto state = std::make_shared<State>();
  state->out = state_->out;
  state->sink = state_->sink;
  state->level = state_->level;
  state->prefix = prefix.empty()
                      ? state_->prefix
                      : (state_->prefix.empty() ? std::string(prefix)
                                                : state_->prefix + "." + std::string(prefix));
  return Logger(std::move(state));
}

Logger Logger::with_prefix(std::string_view key, std::string_view value) const {
  return with(std::format("{}={}", key, value));
}

void Logger::log(LogLevel level, std::string_view msg,
                 std::initializer_list<std::pair<std::string_view, std::string>> fields) const {
  if (!state_ || (state_->out == nullptr && !state_->sink) ||
      static_cast<int>(level) < static_cast<int>(state_->level)) {
    return;
  }
  static constexpr const char* names[] = {"DEBUG", "INFO", "WARN", "ERROR"};
  const auto now = std::chrono::system_clock::now();
  const auto t = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  gmtime_r(&t, &tm);
  std::ostringstream line;
  line << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ") << " level=" << names[static_cast<int>(level)];
  if (!state_->prefix.empty()) {
    line << " logger=" << state_->prefix;
  }
  line << " msg=" << msg;
  for (const auto& [k, v] : fields) {
    line << ' ' << k << '=' << v;
  }
  line << '\n';
  const std::string text = line.str();
  std::lock_guard lock(state_->mutex);
  if (state_->sink) {
    state_->sink(text);
  } else {
    (*state_->out) << text;
    state_->out->flush();
  }
}

}
