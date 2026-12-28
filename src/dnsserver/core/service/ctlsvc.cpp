#include "service/ctlsvc.hpp"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>

#include "core/json.hpp"
#include "core/json_codec.hpp"
#include "core/version.hpp"

namespace nine::ctlsvc {

namespace {

constexpr int kPollMillis = 100;
constexpr int kSocketTimeoutSeconds = 5;

Json error_response(std::string message) {
  Json::Object object;
  object["code"] = Json("");
  object["msg"] = Json(std::move(message));
  return Json(std::move(object));
}

Json dns_settings_json(const dnssvc::Config& c) {
  Json::Object o;
  o["upstream_mode"] = Json(dnssvc::to_string(c.upstream_mode));
  o["addresses"] = to_json(c.addresses);
  o["bootstrap_servers"] = to_json(c.bootstrap_servers);
  o["upstream_servers"] = to_json(c.upstream_servers);
  o["dns64_prefixes"] = to_json(c.dns64_prefixes);
  o["upstream_timeout"] = to_json(c.upstream_timeout);
  o["ratelimit"] = Json(c.ratelimit);
  o["queue_limit"] = Json(c.queue_limit);
  o["cache_size"] = Json(c.cache_size);
  o["bootstrap_prefer_ipv6"] = Json(c.bootstrap_prefer_ipv6);
  o["dnssec"] = Json(c.dnssec_enabled);
  o["refuse_any"] = Json(c.refuse_any);
  o["use_dns64"] = Json(c.use_dns64);
  return Json(std::move(o));
}

template <typename T>
Result<NonRemovable<T>> get_patch(const Json& root, std::string_view key) {
  const Json* v = root.find(key);
  if (!v) return NonRemovable<T>{};
  return NonRemovable<T>::from_json(*v);
}

std::string info_response(std::chrono::system_clock::time_point start) {
  Json::Object o;
#if defined(__x86_64__)
  o["arch"] = Json("amd64");
#elif defined(__aarch64__)
  o["arch"] = Json("arm64");
#elif defined(__i386__)
  o["arch"] = Json("386");
#else
  o["arch"] = Json("unknown");
#endif
  o["channel"] = Json(version::channel());
  o["os"] = Json("linux");
  const double ms =
      std::chrono::duration<double, std::milli>(start.time_since_epoch()).count();
  o["start"] = Json(ms);
  o["version"] = Json(version::version_string());
  return Json(std::move(o)).dump();
}

Result<std::string> patch_dns(configmgr::Manager& manager, const Json& root) {
  const Json* value = root.find("value");
  if (!value || !value->is_object()) {
    return std::unexpected(std::string("decoding: expected value object"));
  }
  auto dnsSvc = manager.dns();
  if (!dnsSvc) return std::unexpected(std::string("no dns service"));
  auto newConf = dnsSvc->config();

  {
    const Json* v = value->find("upstream_mode");
    if (v && v->is_null()) {
      return std::unexpected(std::string("decoding: property cannot be removed"));
    }
    if (v) {
      if (!v->is_string()) {
        return std::unexpected(std::string("decoding: expected string for upstream_mode"));
      }
      auto mode = dnssvc::parse_upstream_mode(v->as_string());
      if (!mode) {
        return std::unexpected(std::format("decoding: unknown upstream mode {}", v->as_string()));
      }
      newConf.upstream_mode = *mode;
    }
  }

  auto apply = [&](auto& field, std::string_view key) -> std::optional<std::string> {
    using T = std::decay_t<decltype(field)>;
    auto parsed = get_patch<T>(*value, key);
    if (!parsed) return std::format("decoding: {}", parsed.error());
    parsed->set(field);
    return std::nullopt;
  };

  if (auto e = apply(newConf.addresses, "addresses")) return std::unexpected(*e);
  if (auto e = apply(newConf.bootstrap_servers, "bootstrap_servers")) return std::unexpected(*e);
  if (auto e = apply(newConf.upstream_servers, "upstream_servers")) return std::unexpected(*e);
  if (auto e = apply(newConf.dns64_prefixes, "dns64_prefixes")) return std::unexpected(*e);
  if (auto e = apply(newConf.upstream_timeout, "upstream_timeout")) return std::unexpected(*e);
  if (newConf.upstream_timeout <= std::chrono::nanoseconds::zero()) {
    return std::unexpected(std::string("validating: upstream_timeout: must be positive"));
  }

  {
    auto cacheRes = get_patch<std::int64_t>(*value, "cache_size");
    if (!cacheRes) return std::unexpected(std::format("decoding: {}", cacheRes.error()));
    if (cacheRes->is_set) {
      newConf.cache_size = cacheRes->value;
      newConf.cache_enabled = cacheRes->value > 0;
    }
  }
  if (auto e = apply(newConf.ratelimit, "ratelimit")) return std::unexpected(*e);
  if (auto e = apply(newConf.queue_limit, "queue_limit")) return std::unexpected(*e);
  if (newConf.queue_limit < 0) {
    return std::unexpected(std::string("validating: queue_limit: must not be negative"));
  }
  if (auto e = apply(newConf.bootstrap_prefer_ipv6, "bootstrap_prefer_ipv6")) {
    return std::unexpected(*e);
  }
  if (auto e = apply(newConf.dnssec_enabled, "dnssec")) return std::unexpected(*e);
  if (auto e = apply(newConf.refuse_any, "refuse_any")) return std::unexpected(*e);
  if (auto e = apply(newConf.use_dns64, "use_dns64")) return std::unexpected(*e);

  for (const auto& raw : newConf.upstream_servers) {
    if (auto err = dnssvc::validate_upstream_address(raw)) {
      return std::unexpected(
          std::format("validating: upstream_servers: \"{}\": {}", raw, *err));
    }
  }
  for (const auto& raw : newConf.bootstrap_servers) {
    if (!AddrPort::parse(raw) && !IpAddr::parse(raw)) {
      return std::unexpected(std::format(
          "validating: bootstrap_servers: \"{}\": expected an IP address or IP:port", raw));
    }
  }

  auto upd = manager.restart_dns(newConf);
  if (!upd) return std::unexpected(std::format("updating: {}", upd.error()));
  Json::Object o;
  o["dns"] = dns_settings_json(newConf);
  return Json(std::move(o)).dump();
}

void set_timeouts(int fd) {
  timeval timeout{};
  timeout.tv_sec = kSocketTimeoutSeconds;
  (void)::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
  (void)::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
}

sockaddr_un unix_address(std::string_view path) {
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  std::memcpy(addr.sun_path, path.data(), path.size());
  addr.sun_path[path.size()] = '\0';
  return addr;
}

bool socket_is_active(const std::string& path) {
  const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  const auto addr = unix_address(path);
  const int rc = ::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
  ::close(fd);
  return rc == 0;
}

}  // namespace

std::string socket_path_for_config(const std::string& config_file) {
  const std::filesystem::path parent = std::filesystem::path(config_file).parent_path();
  if (parent.empty()) return "control.sock";
  return (parent / "control.sock").string();
}

std::string handle_request(configmgr::Manager& manager, std::string_view request_json,
                            std::chrono::system_clock::time_point start) {
  try {
    Json root;
    try {
      root = Json::parse(request_json);
    } catch (const std::exception& e) {
      return error_response(std::format("decoding: {}", e.what())).dump();
    }
    if (!root.is_object()) return error_response("decoding: expected JSON object").dump();
    const Json* op_value = root.find("op");
    if (!op_value || !op_value->is_string()) {
      return error_response("decoding: op must be a string").dump();
    }
    const std::string& op = op_value->as_string();
    if (op == "health") {
      Json::Object o;
      o["ok"] = Json(true);
      return Json(std::move(o)).dump();
    }
    if (op == "info") return info_response(start);
    if (op == "settings.get") {
      auto dnsSvc = manager.dns();
      if (!dnsSvc) return error_response("no dns service").dump();
      Json::Object o;
      o["dns"] = dns_settings_json(dnsSvc->config());
      return Json(std::move(o)).dump();
    }
    if (op == "settings.patch_dns") {
      auto result = patch_dns(manager, root);
      if (!result) return error_response(result.error()).dump();
      return *result;
    }
    return error_response(std::format("unknown operation: {}", op)).dump();
  } catch (const std::exception& e) {
    return error_response(std::format("internal: {}", e.what())).dump();
  }
}

Result<std::string> make_request(std::string_view op, std::string_view body_json) {
  Json::Object request;
  request["op"] = Json(std::string(op));
  const auto first = body_json.find_first_not_of(" \t\r\n");
  if (first != std::string_view::npos) {
    try {
      request["value"] = Json::parse(body_json);
    } catch (const std::exception& e) {
      return std::unexpected(std::format("invalid JSON request body: {}", e.what()));
    }
  }
  return Json(std::move(request)).dump();
}

Result<std::string> request(std::string_view socket_path, std::string_view request_line) {
  if (socket_path.empty() || socket_path.size() >= sizeof(sockaddr_un::sun_path)) {
    return std::unexpected(std::string("invalid control socket path"));
  }
  const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) {
    return std::unexpected(std::format("creating control socket: {}", std::strerror(errno)));
  }
  set_timeouts(fd);
  const auto addr = unix_address(socket_path);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
    const int err = errno;
    ::close(fd);
    return std::unexpected(
        std::format("connecting to control socket {}: {}", socket_path, std::strerror(err)));
  }

  std::string outgoing(request_line);
  outgoing.push_back('\n');
  std::size_t sent = 0;
  while (sent < outgoing.size()) {
    const ssize_t n = ::send(fd, outgoing.data() + sent, outgoing.size() - sent, MSG_NOSIGNAL);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) {
      const int err = errno;
      ::close(fd);
      return std::unexpected(std::format("writing control request: {}", std::strerror(err)));
    }
    sent += static_cast<std::size_t>(n);
  }

  std::string response;
  char buffer[4096];
  while (response.size() <= kMaxResponseBytes) {
    const ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
    if (n < 0) {
      if (errno == EINTR) continue;
      const int err = errno;
      ::close(fd);
      return std::unexpected(std::format("reading control response: {}", std::strerror(err)));
    }
    if (n == 0) break;
    response.append(buffer, static_cast<std::size_t>(n));
    if (response.find('\n') != std::string::npos) break;
  }
  ::close(fd);
  if (response.size() > kMaxResponseBytes) {
    return std::unexpected(std::string("control response is too large"));
  }
  const auto nl = response.find('\n');
  if (nl != std::string::npos) response.resize(nl);
  if (response.empty()) return std::unexpected(std::string("empty control response"));
  return response;
}

struct Service::Impl {
  Config cfg;
  std::mutex mutex;
  std::atomic<bool> running{false};
  int listen_fd = -1;
  bool socket_created = false;
  std::thread accept_thread;

  explicit Impl(Config c) : cfg(std::move(c)) {}

  Result<> open_socket() {
    const std::string& path = cfg.socket_path;
    if (path.empty()) return std::unexpected(std::string("control socket path is empty"));
    if (path.size() >= sizeof(sockaddr_un::sun_path)) {
      return std::unexpected(std::format("control socket path is too long: {}", path));
    }
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(path, ec);
    if (!ec && status.type() != std::filesystem::file_type::not_found) {
      if (status.type() != std::filesystem::file_type::socket) {
        return std::unexpected(
            std::format("control socket path exists and is not a socket: {}", path));
      }
      if (socket_is_active(path)) {
        return std::unexpected(std::format("control socket already in use: {}", path));
      }
      std::filesystem::remove(path, ec);
      if (ec) {
        return std::unexpected(
            std::format("removing stale control socket {}: {}", path, ec.message()));
      }
    }

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
      return std::unexpected(std::format("creating control socket: {}", std::strerror(errno)));
    }
    const auto addr = unix_address(path);
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
      const int err = errno;
      ::close(fd);
      return std::unexpected(
          std::format("binding control socket {}: {}", path, std::strerror(err)));
    }
    if (::chmod(path.c_str(), S_IRUSR | S_IWUSR) != 0) {
      const int err = errno;
      ::close(fd);
      std::error_code ignored;
      std::filesystem::remove(path, ignored);
      return std::unexpected(
          std::format("setting control socket permissions {}: {}", path, std::strerror(err)));
    }
    if (::listen(fd, 8) != 0) {
      const int err = errno;
      ::close(fd);
      std::error_code ignored;
      std::filesystem::remove(path, ignored);
      return std::unexpected(
          std::format("listening on control socket {}: {}", path, std::strerror(err)));
    }
    listen_fd = fd;
    socket_created = true;
    return {};
  }

  void serve_client(int fd) {
    set_timeouts(fd);
    std::string line;
    char buffer[4096];
    bool complete = false;
    while (line.size() <= kMaxRequestBytes) {
      const ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
      if (n < 0) {
        if (errno == EINTR) continue;
        return;
      }
      if (n == 0) break;
      line.append(buffer, static_cast<std::size_t>(n));
      const auto nl = line.find('\n');
      if (nl != std::string::npos) {
        line.resize(nl);
        complete = true;
        break;
      }
    }
    if (line.size() > kMaxRequestBytes) {
      line.clear();
      complete = true;
    }
    if (!complete && line.empty()) return;
    if (!line.empty() && line.back() == '\r') line.pop_back();

    const std::string response =
        line.size() > kMaxRequestBytes
            ? error_response("request is too large").dump()
            : handle_request(*cfg.manager, line, cfg.start);
    const std::string outgoing = response + "\n";
    std::size_t sent = 0;
    while (sent < outgoing.size()) {
      const ssize_t n = ::send(fd, outgoing.data() + sent, outgoing.size() - sent, MSG_NOSIGNAL);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;
      sent += static_cast<std::size_t>(n);
    }
  }

  void accept_loop() {
    while (running.load()) {
      pollfd pfd{listen_fd, POLLIN, 0};
      const int ready = ::poll(&pfd, 1, kPollMillis);
      if (ready < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (ready == 0) continue;
      if (!(pfd.revents & POLLIN)) continue;
      const int client = ::accept4(listen_fd, nullptr, nullptr, SOCK_CLOEXEC);
      if (client < 0) continue;
      serve_client(client);
      ::close(client);
    }
  }
};

Service::Service(Config config) : impl_(std::make_unique<Impl>(std::move(config))) {}

Service::~Service() {
  if (impl_ && impl_->running.load()) (void)shutdown();
}

Result<> Service::start() {
  auto& im = *impl_;
  std::lock_guard lock(im.mutex);
  if (im.running.load()) return {};
  if (im.cfg.manager == nullptr) {
    return std::unexpected(std::string("config manager is not set"));
  }
  if (auto opened = im.open_socket(); !opened) return opened;
  im.running.store(true);
  im.accept_thread = std::thread([&im] { im.accept_loop(); });
  return {};
}

Result<> Service::shutdown() {
  auto& im = *impl_;
  std::thread thread;
  int fd = -1;
  {
    std::lock_guard lock(im.mutex);
    if (!im.running.load()) return {};
    im.running.store(false);
    thread = std::move(im.accept_thread);
    fd = im.listen_fd;
    im.listen_fd = -1;
    if (im.socket_created) {
      std::error_code ec;
      std::filesystem::remove(im.cfg.socket_path, ec);
      im.socket_created = false;
    }
  }
  if (fd >= 0) ::close(fd);
  if (thread.joinable()) thread.join();
  return {};
}

Config Service::config() const { return impl_->cfg; }

}  // namespace nine::ctlsvc
