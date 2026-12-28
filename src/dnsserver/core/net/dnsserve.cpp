#include "net/dnsserve.hpp"

#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <deque>
#include <list>
#include <mutex>
#include <span>
#include <thread>
#include <utility>

#include "dns/dns.hpp"
#include "util/guard.hpp"

namespace nine::dnsserve {

namespace {

constexpr int kPollMillis = 100;

bool recv_full(int fd, std::uint8_t* data, std::size_t n) {
  std::size_t done = 0;
  while (done < n) {
    const ssize_t r = ::recv(fd, data + done, n - done, 0);
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) return false;
    done += static_cast<std::size_t>(r);
  }
  return true;
}

bool send_full(int fd, const std::uint8_t* data, std::size_t n) {
  std::size_t done = 0;
  while (done < n) {
    const ssize_t w = ::send(fd, data + done, n - done, MSG_NOSIGNAL);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) return false;
    done += static_cast<std::size_t>(w);
  }
  return true;
}

std::vector<std::uint8_t> clamp_udp_response(std::string_view query,
                                             std::vector<std::uint8_t> resp) {
  if (resp.size() <= 512) return resp;
  std::size_t max_size = 512;
  if (auto msg = dns::Message::parse(query); msg && msg->edns && msg->edns->udp_size >= 512) {
    max_size = std::min<std::size_t>(msg->edns->udp_size, dns::kMaxUdpResponse);
  }
  if (resp.size() <= max_size) return resp;
  auto rebuilt = dns::Message::parse(
      std::string_view(reinterpret_cast<const char*>(resp.data()), resp.size()));
  if (rebuilt) {
    if (auto wire = rebuilt->serialize(max_size)) return std::move(*wire);
  }
  if (resp.size() < 12) return {};
  resp[2] = static_cast<std::uint8_t>(resp[2] | 0x02);
  resp[4] = 0;
  resp[5] = 0;
  resp[6] = 0;
  resp[7] = 0;
  resp[8] = 0;
  resp[9] = 0;
  resp[10] = 0;
  resp[11] = 0;
  resp.resize(12);
  return resp;
}

struct Datagram {
  std::vector<std::uint8_t> data;
  sockaddr_storage peer{};
  socklen_t peer_len = 0;
};

struct UdpQueue {
  std::mutex mutex;
  std::condition_variable ready;
  std::deque<Datagram> items;
};

struct Connection {
  int fd = -1;
  IpAddr client;
  std::chrono::steady_clock::time_point deadline;
  bool waiting = true;
  bool done = false;
  std::thread thread;
};

}

void serve_tcp(int fd, const IpAddr& client, const std::function<void()>& request_received,
               const Handler& handler) {
  std::array<std::uint8_t, 2> prefix{};
  if (!recv_full(fd, prefix.data(), prefix.size())) return;
  const std::size_t len = (static_cast<std::size_t>(prefix[0]) << 8) | prefix[1];
  if (len < 12) {
    std::vector<std::uint8_t> junk(len);
    std::size_t got = 0;
    while (got < len) {
      const ssize_t r = ::recv(fd, junk.data() + got, len - got, MSG_DONTWAIT);
      if (r <= 0) break;
      got += static_cast<std::uint64_t>(r);
    }
    return;
  }
  std::vector<std::uint8_t> packet(len);
  if (!recv_full(fd, packet.data(), len)) return;
  request_received();

  const auto resp =
      handler(std::string_view(reinterpret_cast<const char*>(packet.data()), len), client);
  if (resp.empty() || resp.size() > 0xFFFF) return;
  std::vector<std::uint8_t> framed{static_cast<std::uint8_t>(resp.size() >> 8),
                                   static_cast<std::uint8_t>(resp.size() & 0xFF)};
  framed.insert(framed.end(), resp.begin(), resp.end());
  (void)send_full(fd, framed.data(), framed.size());
}

Handler servfail_on_error(Handler handler, Logger logger) {
  return [handler = std::move(handler), logger = std::move(logger)](std::string_view packet,
                                                                    const IpAddr& client) {
    std::vector<std::uint8_t> resp;
    if (!run_guarded(logger, "handling dns query", [&] { resp = handler(packet, client); })) {
      resp.clear();
      (void)run_guarded(logger, "answering failed dns query", [&] {
        if (dns::is_query(packet)) {
          resp = dns::make_error_response(packet, static_cast<std::uint16_t>(dns::RCode::ServFail));
        }
      });
    }
    return resp;
  };
}

Handler limit_concurrent(Handler handler, std::size_t limit, Refusal refuse) {
  struct Slot {
    std::atomic<std::size_t>& active;
    ~Slot() { active.fetch_sub(1); }
  };
  return [handler = std::move(handler), limit, refuse = std::move(refuse),
          active = std::make_shared<std::atomic<std::size_t>>(0)](std::string_view packet,
                                                                  const IpAddr& client) {
    const bool full = active->fetch_add(1) >= limit;
    const Slot slot{*active};
    return full ? refuse(packet) : handler(packet, client);
  };
}

struct Listeners::Impl {
  explicit Impl(Options o) : options(std::move(o)) {}

  Options options;
  std::atomic<bool> stopping{false};
  std::vector<std::thread> threads;
  std::list<UdpQueue> queues;

  std::mutex conns_mutex;
  std::list<Connection> conns;

  void read_udp(int fd, UdpQueue& queue) {
    std::array<std::uint8_t, 65535> buf;
    while (!stopping.load()) {
      pollfd pfd{fd, POLLIN, 0};
      if (::poll(&pfd, 1, kPollMillis) <= 0) continue;
      (void)run_guarded(options.logger, "receiving dns query",
                        [&] { receive_udp(fd, queue, buf); });
    }
  }

  void receive_udp(int fd, UdpQueue& queue, std::span<std::uint8_t> buf) {
    Datagram d;
    d.peer_len = sizeof(d.peer);
    const ssize_t n = ::recvfrom(fd, buf.data(), buf.size(), MSG_DONTWAIT,
                                 reinterpret_cast<sockaddr*>(&d.peer), &d.peer_len);
    if (n <= 0) return;
    d.data.assign(buf.begin(), buf.begin() + n);
    {
      std::lock_guard lock(queue.mutex);
      if (queue.items.size() < options.udp_queue) {
        queue.items.push_back(std::move(d));
        queue.ready.notify_one();
        return;
      }
    }
    if (!options.queue_full_handler) return;
    const std::string_view query(reinterpret_cast<const char*>(d.data.data()), d.data.size());
    auto resp = options.queue_full_handler(query);
    if (!resp.empty()) {
      resp = clamp_udp_response(query, std::move(resp));
      ::sendto(fd, resp.data(), resp.size(), 0, reinterpret_cast<const sockaddr*>(&d.peer),
               d.peer_len);
    }
  }

  void work_udp(int fd, UdpQueue& queue, const Handler& handler) {
    while (true) {
      Datagram d;
      {
        std::unique_lock lock(queue.mutex);
        queue.ready.wait(lock, [&] { return stopping.load() || !queue.items.empty(); });
        if (stopping.load()) return;
        d = std::move(queue.items.front());
        queue.items.pop_front();
      }
      const auto client =
          AddrPort::from_sockaddr(reinterpret_cast<const sockaddr*>(&d.peer), d.peer_len).addr;
      const std::string_view query(reinterpret_cast<const char*>(d.data.data()), d.data.size());
      auto resp = handler(query, client);
      if (!resp.empty()) {
        resp = clamp_udp_response(query, std::move(resp));
        ::sendto(fd, resp.data(), resp.size(), 0, reinterpret_cast<const sockaddr*>(&d.peer),
                 d.peer_len);
      }
    }
  }

  void reap_locked() {
    const auto now = std::chrono::steady_clock::now();
    for (auto it = conns.begin(); it != conns.end();) {
      if (it->done) {
        it->thread.join();
        it = conns.erase(it);
        continue;
      }
      if (it->waiting && now >= it->deadline) {
        ::shutdown(it->fd, SHUT_RDWR);
        it->waiting = false;
      }
      ++it;
    }
  }

  void accept_streams(int fd, const StreamHandler& handler) {
    while (!stopping.load()) {
      pollfd pfd{fd, POLLIN, 0};
      const int ready = ::poll(&pfd, 1, kPollMillis);
      {
        std::lock_guard lock(conns_mutex);
        reap_locked();
      }
      if (ready <= 0) continue;
      sockaddr_storage peer{};
      socklen_t peer_len = sizeof(peer);
      const int client_fd =
          ::accept4(fd, reinterpret_cast<sockaddr*>(&peer), &peer_len, SOCK_CLOEXEC);
      if (client_fd < 0) continue;
      start_connection(
          client_fd,
          AddrPort::from_sockaddr(reinterpret_cast<const sockaddr*>(&peer), peer_len).addr,
          handler);
    }
  }

  void start_connection(int fd, const IpAddr& client, const StreamHandler& handler) {
    const auto timeout = options.stream_timeout;
    const timeval tv{static_cast<time_t>(timeout.count() / 1000),
                     static_cast<suseconds_t>((timeout.count() % 1000) * 1000)};
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    std::lock_guard lock(conns_mutex);
    const auto same_client = std::ranges::count_if(
        conns, [&](const Connection& c) { return !c.done && c.client == client; });
    if (conns.size() >= options.max_connections ||
        static_cast<std::size_t>(same_client) >= options.max_connections_per_client) {
      ::close(fd);
      return;
    }
    const bool started = run_guarded(options.logger, "starting dns connection", [&] {
      Connection& conn = conns.emplace_back();
      conn.fd = fd;
      conn.client = client;
      conn.deadline = std::chrono::steady_clock::now() + timeout;
      try {
        conn.thread = std::thread([this, &conn, &handler] { serve_stream(conn, handler); });
      } catch (...) {
        conns.pop_back();
        throw;
      }
    });
    if (!started) ::close(fd);
  }

  void serve_stream(Connection& conn, const StreamHandler& handler) {
    (void)run_guarded(options.logger, "serving dns connection", [&] {
      handler(conn.fd, conn.client, [this, &conn] {
        std::lock_guard guard(conns_mutex);
        conn.waiting = false;
      });
    });
    std::lock_guard guard(conns_mutex);
    ::close(conn.fd);
    conn.done = true;
  }

  void stop() {
    stopping.store(true);
    for (auto& queue : queues) {
      {
        std::lock_guard lock(queue.mutex);
      }
      queue.ready.notify_all();
    }
    for (auto& t : threads) t.join();
    threads.clear();
    queues.clear();

    {
      std::lock_guard lock(conns_mutex);
      for (const auto& c : conns) {
        if (!c.done) ::shutdown(c.fd, SHUT_RDWR);
      }
    }
    for (auto& c : conns) c.thread.join();
    conns.clear();
    stopping.store(false);
  }

  std::list<Handler> udp_handlers;
  std::list<StreamHandler> stream_handlers;
};

Listeners::Listeners(Options options) : impl_(std::make_unique<Impl>(std::move(options))) {}

Listeners::~Listeners() { stop(); }

void Listeners::add_udp(int fd, Handler handler) {
  Impl* im = impl_.get();
  UdpQueue& queue = im->queues.emplace_back();
  const Handler& stored =
      im->udp_handlers.emplace_back(servfail_on_error(std::move(handler), im->options.logger));
  im->threads.emplace_back([im, fd, &queue] { im->read_udp(fd, queue); });
  for (std::size_t i = 0; i < im->options.udp_workers; ++i) {
    im->threads.emplace_back([im, fd, &queue, &stored] { im->work_udp(fd, queue, stored); });
  }
}

void Listeners::add_tcp(int fd, Handler handler) {
  add_stream(fd, [handler = servfail_on_error(std::move(handler), impl_->options.logger)](
                     int conn, const IpAddr& client, const std::function<void()>& received) {
    serve_tcp(conn, client, received, handler);
  });
}

void Listeners::add_stream(int fd, StreamHandler handler) {
  Impl* im = impl_.get();
  const StreamHandler& stored = im->stream_handlers.emplace_back(std::move(handler));
  im->threads.emplace_back([im, fd, &stored] { im->accept_streams(fd, stored); });
}

void Listeners::stop() {
  impl_->stop();
  impl_->udp_handlers.clear();
  impl_->stream_handlers.clear();
}

}
