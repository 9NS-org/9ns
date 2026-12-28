
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "dns/dns.hpp"
#include "net/dnsserve.hpp"

#include "support/ninetest.hpp"

using namespace nine;
using namespace std::chrono_literals;

namespace {

int& failures = ninetest::Harness::instance().failures_ref();

std::string_view view_of(const std::vector<std::uint8_t>& data) {
  return {reinterpret_cast<const char*>(data.data()), data.size()};
}

std::pair<int, AddrPort> bind_loopback(int type) {
  const int fd = ::socket(AF_INET, type | SOCK_CLOEXEC, 0);
  CHECK(fd >= 0);
  const auto parsed = AddrPort::parse("127.0.0.1:0");
  CHECK(parsed.has_value());
  socklen_t len = 0;
  auto ss = parsed->to_sockaddr(len);
  CHECK(::bind(fd, reinterpret_cast<sockaddr*>(&ss), len) == 0);
  len = sizeof(ss);
  CHECK(::getsockname(fd, reinterpret_cast<sockaddr*>(&ss), &len) == 0);
  return {fd, AddrPort::from_sockaddr(reinterpret_cast<sockaddr*>(&ss), len)};
}

template <typename Pred>
bool wait_until(Pred pred, std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (pred()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return pred();
}

class UdpClient {
 public:
  explicit UdpClient(const AddrPort& server) {
    fd_ = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    CHECK(fd_ >= 0);
    socklen_t len = 0;
    const auto ss = server.to_sockaddr(len);
    CHECK(::connect(fd_, reinterpret_cast<const sockaddr*>(&ss), len) == 0);
  }
  ~UdpClient() {
    if (fd_ >= 0) ::close(fd_);
  }
  UdpClient(const UdpClient&) = delete;
  UdpClient& operator=(const UdpClient&) = delete;

  void send(const std::vector<std::uint8_t>& data) const {
    CHECK(::send(fd_, data.data(), data.size(), MSG_NOSIGNAL) ==
          static_cast<ssize_t>(data.size()));
  }

  std::vector<std::uint8_t> receive(std::chrono::milliseconds timeout) const {
    pollfd pfd{fd_, POLLIN, 0};
    if (::poll(&pfd, 1, static_cast<int>(timeout.count())) <= 0) return {};
    std::vector<std::uint8_t> out(65535);
    const ssize_t n = ::recv(fd_, out.data(), out.size(), 0);
    out.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
    return out;
  }

 private:
  int fd_ = -1;
};

class TcpClient {
 public:
  explicit TcpClient(const AddrPort& server) {
    fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    CHECK(fd_ >= 0);
    socklen_t len = 0;
    const auto ss = server.to_sockaddr(len);
    CHECK(::connect(fd_, reinterpret_cast<const sockaddr*>(&ss), len) == 0);
  }
  ~TcpClient() {
    if (fd_ >= 0) ::close(fd_);
  }
  TcpClient(const TcpClient&) = delete;
  TcpClient& operator=(const TcpClient&) = delete;

  void send_all(const std::vector<std::uint8_t>& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
      const ssize_t n = ::send(fd_, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
      CHECK(n > 0);
      if (n <= 0) return;
      sent += static_cast<std::size_t>(n);
    }
  }

  void send_query(const std::vector<std::uint8_t>& packet) {
    std::vector<std::uint8_t> framed{static_cast<std::uint8_t>(packet.size() >> 8),
                                     static_cast<std::uint8_t>(packet.size() & 0xFF)};
    framed.insert(framed.end(), packet.begin(), packet.end());
    send_all(framed);
  }

  bool read_exact(std::vector<std::uint8_t>& out, std::size_t n,
                  std::chrono::milliseconds timeout) {
    out.assign(n, 0);
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::size_t got = 0;
    while (got < n) {
      const auto remain = std::chrono::duration_cast<std::chrono::milliseconds>(
          deadline - std::chrono::steady_clock::now());
      if (remain.count() <= 0) return false;
      pollfd pfd{fd_, POLLIN, 0};
      if (::poll(&pfd, 1, static_cast<int>(remain.count())) <= 0) return false;
      const ssize_t r = ::recv(fd_, out.data() + got, n - got, 0);
      if (r <= 0) return false;
      got += static_cast<std::size_t>(r);
    }
    return true;
  }

  bool read_response(std::vector<std::uint8_t>& out, std::chrono::milliseconds timeout) {
    std::vector<std::uint8_t> prefix;
    if (!read_exact(prefix, 2, timeout)) return false;
    const std::size_t len =
        (static_cast<std::size_t>(prefix[0]) << 8) | static_cast<std::size_t>(prefix[1]);
    return read_exact(out, len, timeout);
  }

  bool wait_eof(std::chrono::milliseconds timeout) {
    pollfd pfd{fd_, POLLIN, 0};
    if (::poll(&pfd, 1, static_cast<int>(timeout.count())) <= 0) return false;
    std::uint8_t byte = 0;
    return ::recv(fd_, &byte, 1, 0) == 0;
  }

 private:
  int fd_ = -1;
};

std::vector<std::uint8_t> query_wire(std::string_view name, std::uint16_t id) {
  auto wire = dns::make_query(std::string(name), 1, id).serialize();
  CHECK(wire.has_value());
  return wire.value_or(std::vector<std::uint8_t>{});
}

std::vector<std::uint8_t> echo_response(std::string_view packet, const IpAddr&) {
  auto req = dns::Message::parse(packet);
  if (!req) return {};
  dns::Message out;
  out.header.id = req->header.id;
  out.header.qr = true;
  out.header.rd = req->header.rd;
  out.header.ra = true;
  out.questions = req->questions;
  if (!req->questions.empty()) {
    out.answers = {dns::make_a(req->questions.front().name, *IpAddr::parse("192.0.2.1"), 60)};
  }
  auto wire = out.serialize();
  return wire.value_or(std::vector<std::uint8_t>{});
}

std::string question_name(std::string_view packet) {
  auto msg = dns::Message::parse(packet);
  if (!msg || msg->questions.empty()) return {};
  return msg->questions.front().name;
}

class BlockingHandler {
 public:
  dnsserve::Handler handler() {
    return [this](std::string_view packet, const IpAddr& client) {
      entered_.fetch_add(1);
      (void)wait_until([this] { return released_.load(); }, 10s);
      return echo_response(packet, client);
    };
  }
  bool wait_entered(int count, std::chrono::milliseconds timeout) {
    return wait_until([this, count] { return entered_.load() >= count; }, timeout);
  }
  void release() { released_.store(true); }

 private:
  std::atomic<int> entered_{0};
  std::atomic<bool> released_{false};
};

dnsserve::StreamHandler tcp_handler(const dnsserve::Handler& handler) {
  return [handler](int conn, const IpAddr& client, const std::function<void()>& received) {
    dnsserve::serve_tcp(conn, client, received, handler);
  };
}

void test_udp_echo_and_drop() {
  auto [fd, addr] = bind_loopback(SOCK_DGRAM);
  dnsserve::Listeners listeners;
  listeners.add_udp(fd, [](std::string_view packet, const IpAddr& client) {
    if (question_name(packet).starts_with("drop")) return std::vector<std::uint8_t>{};
    return echo_response(packet, client);
  });
  UdpClient client(addr);

  client.send(query_wire("www.example", 0x1111));
  const auto raw = client.receive(2s);
  const auto msg = dns::Message::parse(view_of(raw));
  CHECK(msg && msg->header.id == 0x1111 && msg->header.qr && msg->answers.size() == 1);

  client.send(query_wire("drop.example", 0x2222));
  CHECK(client.receive(300ms).empty());

  listeners.stop();
  ::close(fd);
}

void test_failing_handler() {
  std::atomic<int> logged{0};
  dnsserve::Options options;
  options.logger = Logger::create_with_sink([&logged](std::string_view) { ++logged; });
  options.udp_workers = 1;
  const dnsserve::Handler handler = [](std::string_view packet, const IpAddr& client) {
    const auto name = question_name(packet);
    if (name.starts_with("std")) throw std::runtime_error("handler failure");
    if (name.starts_with("other")) throw 42;
    return echo_response(packet, client);
  };
  const auto check = [](const std::vector<std::uint8_t>& raw, std::string_view name,
                        std::uint16_t id) {
    const auto msg = dns::Message::parse(view_of(raw));
    CHECK(msg && msg->header.qr && msg->header.id == id);
    if (msg) CHECK(msg->rcode() == (name == "www.example" ? 0 : 2));
  };
  constexpr std::string_view kNames[] = {"std.example", "other.example", "www.example"};

  auto [udp_fd, udp_addr] = bind_loopback(SOCK_DGRAM);
  auto [tcp_fd, tcp_addr] = bind_loopback(SOCK_STREAM);
  auto [raw_fd, raw_addr] = bind_loopback(SOCK_STREAM);
  CHECK(::listen(tcp_fd, 16) == 0 && ::listen(raw_fd, 16) == 0);
  dnsserve::Listeners listeners(options);
  listeners.add_udp(udp_fd, handler);
  listeners.add_tcp(tcp_fd, handler);
  listeners.add_stream(raw_fd, tcp_handler(handler));

  std::uint16_t id = 0x100;
  std::vector<std::uint8_t> raw;
  const UdpClient udp(udp_addr);
  for (const auto name : kNames) {
    udp.send(query_wire(name, ++id));
    check(udp.receive(2s), name, id);
  }
  for (const auto name : kNames) {
    TcpClient tcp(tcp_addr);
    tcp.send_query(query_wire(name, ++id));
    CHECK(tcp.read_response(raw, 2s));
    check(raw, name, id);
  }
  CHECK(logged.load() == 4);
  for (const auto name : kNames) {
    TcpClient tcp(raw_addr);
    tcp.send_query(query_wire(name, ++id));
    if (name == "www.example") {
      CHECK(tcp.read_response(raw, 2s));
      check(raw, name, id);
    } else {
      CHECK(tcp.wait_eof(2s));
    }
  }

  auto reply = query_wire("std.example", 7);
  reply[2] |= 0x80;
  CHECK(dnsserve::servfail_on_error(handler, Logger::discard())(view_of(reply), {}).empty());

  listeners.stop();
  for (const int fd : {udp_fd, tcp_fd, raw_fd}) ::close(fd);
}

void test_limit_concurrent() {
  const auto refuse = [](std::string_view packet) { return dns::make_error_response(packet, 5); };
  const auto rcode = [](const std::vector<std::uint8_t>& raw) {
    const auto msg = dns::Message::parse(view_of(raw));
    return msg ? static_cast<int>(msg->rcode()) : -1;
  };
  const auto query = query_wire("www.example", 1);

  BlockingHandler blocking;
  const auto limited = dnsserve::limit_concurrent(blocking.handler(), 1, refuse);
  std::thread first([&] { CHECK(rcode(limited(view_of(query), {})) == 0); });
  CHECK(blocking.wait_entered(1, 2s));
  const auto copy = limited;
  CHECK(rcode(copy(view_of(query), {})) == 5);
  blocking.release();
  first.join();
  CHECK(rcode(limited(view_of(query), {})) == 0);

  bool fail = true;
  const auto failing = dnsserve::limit_concurrent(
      [&fail](std::string_view packet, const IpAddr& client) {
        if (fail) throw std::runtime_error("handler failure");
        return echo_response(packet, client);
      },
      1, refuse);
  for (int i = 0; i < 3; ++i) {
    try {
      (void)failing(view_of(query), {});
      CHECK(false);
    } catch (const std::runtime_error&) {
    }
  }
  fail = false;
  CHECK(rcode(failing(view_of(query), {})) == 0);
}

enum class Shed { silent, refuse, fail };

void test_udp_queue_shed(Shed mode) {
  const bool with_handler = mode == Shed::refuse;
  auto [fd, addr] = bind_loopback(SOCK_DGRAM);
  dnsserve::Options options;
  options.udp_workers = 1;
  options.udp_queue = 1;
  std::atomic<int> shed{0};
  if (mode != Shed::silent) {
    options.queue_full_handler = [&shed, mode](std::string_view packet) {
      shed.fetch_add(1);
      if (mode == Shed::fail) throw std::runtime_error("refusal failure");
      return dns::make_error_response(packet, 2);
    };
  }
  dnsserve::Listeners listeners(options);
  BlockingHandler blocking;
  listeners.add_udp(fd, blocking.handler());
  UdpClient client(addr);

  client.send(query_wire("first.example", 1));
  CHECK(blocking.wait_entered(1, 2s));
  client.send(query_wire("second.example", 2));

  bool shed_seen = false;
  for (int i = 0; i < 20 && !shed_seen; ++i) {
    client.send(query_wire("probe.example", static_cast<std::uint16_t>(0x9000 + i)));
    const auto raw = client.receive(100ms);
    if (!raw.empty()) {
      const auto msg = dns::Message::parse(view_of(raw));
      shed_seen = msg && msg->rcode() == 2;
    }
  }
  if (with_handler) {
    CHECK(shed_seen);
    CHECK(shed.load() >= 1);
  } else {
    CHECK(!shed_seen);
  }

  blocking.release();
  bool got_first = false;
  bool got_second = false;
  for (int i = 0; i < 20 && (!got_first || !got_second); ++i) {
    const auto raw = client.receive(200ms);
    if (raw.empty()) continue;
    const auto msg = dns::Message::parse(view_of(raw));
    if (!msg) continue;
    got_first = got_first || msg->header.id == 1;
    got_second = got_second || msg->header.id == 2;
  }
  CHECK(got_first && got_second);
  if (mode == Shed::fail) CHECK(shed.load() >= 1);

  client.send(query_wire("last.example", 3));
  const auto last = dns::Message::parse(view_of(client.receive(2s)));
  CHECK(last && last->header.id == 3);

  listeners.stop();
  ::close(fd);
}

void test_tcp_echo_and_close() {
  auto [fd, addr] = bind_loopback(SOCK_STREAM);
  CHECK(::listen(fd, 16) == 0);
  dnsserve::Listeners listeners;
  listeners.add_stream(fd, tcp_handler(echo_response));
  TcpClient client(addr);

  client.send_query(query_wire("www.example", 0x3333));
  std::vector<std::uint8_t> raw;
  CHECK(client.read_response(raw, 2s));
  const auto msg = dns::Message::parse(view_of(raw));
  CHECK(msg && msg->header.id == 0x3333 && msg->answers.size() == 1);

  CHECK(client.wait_eof(2s));

  listeners.stop();
  ::close(fd);
}

void test_tcp_short_frame_and_empty_response() {
  auto [fd, addr] = bind_loopback(SOCK_STREAM);
  CHECK(::listen(fd, 16) == 0);
  std::atomic<int> calls{0};
  dnsserve::Listeners listeners;
  listeners.add_stream(fd, tcp_handler([&calls](std::string_view packet, const IpAddr& client) {
    calls.fetch_add(1);
    const std::string name = question_name(packet);
    if (name.starts_with("empty")) return std::vector<std::uint8_t>{};
    if (name.starts_with("big")) {
      return std::vector<std::uint8_t>(70000, static_cast<std::uint8_t>(0xAB));
    }
    return echo_response(packet, client);
  }));

  {
    TcpClient client(addr);
    client.send_all({0, 5, 1, 2, 3, 4, 5});
    CHECK(client.wait_eof(2s));
    CHECK(calls.load() == 0);
  }
  {
    TcpClient client(addr);
    client.send_query(query_wire("empty.example", 0x4444));
    CHECK(client.wait_eof(2s));
    CHECK(calls.load() == 1);
  }
  {
    TcpClient client(addr);
    client.send_query(query_wire("big.example", 0x5555));
    CHECK(client.wait_eof(2s));
    CHECK(calls.load() == 2);
  }

  listeners.stop();
  ::close(fd);
}

void test_tcp_idle_timeout() {
  auto [fd, addr] = bind_loopback(SOCK_STREAM);
  CHECK(::listen(fd, 16) == 0);
  dnsserve::Options options;
  options.stream_timeout = 300ms;
  dnsserve::Listeners listeners(options);
  listeners.add_stream(fd, tcp_handler(echo_response));

  {
    TcpClient idle(addr);
    CHECK(idle.wait_eof(3s));
  }
  {
    TcpClient drip(addr);
    drip.send_all({0});
    CHECK(drip.wait_eof(3s));
  }

  listeners.stop();
  ::close(fd);
}

void test_tcp_slow_handler_does_not_block_others() {
  auto [fd, addr] = bind_loopback(SOCK_STREAM);
  CHECK(::listen(fd, 16) == 0);
  std::atomic<bool> release_slow{false};
  dnsserve::Listeners listeners;
  listeners.add_stream(fd, tcp_handler([&](std::string_view packet, const IpAddr& client) {
    if (question_name(packet).starts_with("slow")) {
      (void)wait_until([&] { return release_slow.load(); }, 10s);
    }
    return echo_response(packet, client);
  }));

  TcpClient slow(addr);
  slow.send_query(query_wire("slow.example", 0x6666));
  TcpClient fast(addr);
  fast.send_query(query_wire("fast.example", 0x7777));

  std::vector<std::uint8_t> raw;
  CHECK(fast.read_response(raw, 2s));
  const auto fast_msg = dns::Message::parse(view_of(raw));
  CHECK(fast_msg && fast_msg->header.id == 0x7777 && fast_msg->answers.size() == 1);

  release_slow.store(true);
  CHECK(slow.read_response(raw, 2s));
  const auto slow_msg = dns::Message::parse(view_of(raw));
  CHECK(slow_msg && slow_msg->header.id == 0x6666);

  listeners.stop();
  ::close(fd);
}

void test_tcp_connection_caps() {
  const auto run_case = [](const dnsserve::Options& options) {
    auto [fd, addr] = bind_loopback(SOCK_STREAM);
    CHECK(::listen(fd, 16) == 0);
    dnsserve::Listeners listeners(options);
    listeners.add_stream(fd, tcp_handler(echo_response));

    TcpClient held(addr);
    std::this_thread::sleep_for(150ms);

    {
      TcpClient extra(addr);
      CHECK(extra.wait_eof(2s));
    }

    held.send_query(query_wire("www.example", 0x1112));
    std::vector<std::uint8_t> raw;
    CHECK(held.read_response(raw, 2s));

    listeners.stop();
    ::close(fd);
  };

  {
    dnsserve::Options options;
    options.max_connections_per_client = 1;
    run_case(options);
  }
  {
    dnsserve::Options options;
    options.max_connections = 1;
    run_case(options);
  }
}

void test_stop_waits_for_handlers_and_cuts_connections() {
  {
    auto [fd, addr] = bind_loopback(SOCK_DGRAM);
    dnsserve::Options options;
    options.udp_workers = 1;
    dnsserve::Listeners listeners(options);
    BlockingHandler blocking;
    listeners.add_udp(fd, blocking.handler());
    UdpClient client(addr);
    client.send(query_wire("www.example", 0x1212));
    CHECK(blocking.wait_entered(1, 2s));

    std::atomic<bool> stopped{false};
    std::thread stopper([&] {
      listeners.stop();
      stopped.store(true);
    });
    std::this_thread::sleep_for(250ms);
    CHECK(!stopped.load());

    blocking.release();
    CHECK(wait_until([&] { return stopped.load(); }, 3s));
    stopper.join();
    ::close(fd);
  }
  {
    auto [fd, addr] = bind_loopback(SOCK_STREAM);
    CHECK(::listen(fd, 16) == 0);
    dnsserve::Listeners listeners;
    listeners.add_stream(fd, tcp_handler(echo_response));
    TcpClient idle(addr);
    std::this_thread::sleep_for(150ms);

    listeners.stop();
    CHECK(idle.wait_eof(2s));
    ::close(fd);
  }
}

}

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
  NINE_CASE("test_udp_echo_and_drop", test_udp_echo_and_drop);
  NINE_CASE("test_failing_handler", test_failing_handler);
  NINE_CASE("test_limit_concurrent", test_limit_concurrent);
  test_udp_queue_shed(Shed::silent);
  test_udp_queue_shed(Shed::refuse);
  test_udp_queue_shed(Shed::fail);
  NINE_CASE("test_tcp_echo_and_close", test_tcp_echo_and_close);
  NINE_CASE("test_tcp_short_frame_and_empty_response", test_tcp_short_frame_and_empty_response);
  NINE_CASE("test_tcp_idle_timeout", test_tcp_idle_timeout);
  NINE_CASE("test_tcp_slow_handler_does_not_block_others", test_tcp_slow_handler_does_not_block_others);
  NINE_CASE("test_tcp_connection_caps", test_tcp_connection_caps);
  NINE_CASE("test_stop_waits_for_handlers_and_cuts_connections", test_stop_waits_for_handlers_and_cuts_connections);
  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "all dnsserve tests passed\n";
  return 0;
}
