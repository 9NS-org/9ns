#pragma once


#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "core/log.hpp"
#include "core/net.hpp"

namespace nine::dnsserve {

using Refusal = std::function<std::vector<std::uint8_t>(std::string_view packet)>;

struct Options {
  Logger logger;
  std::size_t udp_workers = 64;
  std::size_t udp_queue = 1024;
  Refusal queue_full_handler = {};
  std::size_t max_connections = 256;
  std::size_t max_connections_per_client = 32;
  std::chrono::milliseconds stream_timeout{5000};
};

using Handler =
    std::function<std::vector<std::uint8_t>(std::string_view packet, const IpAddr& client)>;

Handler servfail_on_error(Handler handler, Logger logger);

Handler limit_concurrent(Handler handler, std::size_t limit, Refusal refuse);

using StreamHandler = std::function<void(int fd, const IpAddr& client,
                                         const std::function<void()>& request_received)>;

void serve_tcp(int fd, const IpAddr& client, const std::function<void()>& request_received,
               const Handler& handler);

class Listeners {
 public:
  explicit Listeners(Options options = {});
  ~Listeners();
  Listeners(const Listeners&) = delete;
  Listeners& operator=(const Listeners&) = delete;

  void add_udp(int fd, Handler handler);
  void add_tcp(int fd, Handler handler);
  void add_stream(int fd, StreamHandler handler);

  void stop();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}
