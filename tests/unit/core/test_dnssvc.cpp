
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <thread>

#include "config/config.hpp"
#include "config/configmgr.hpp"
#include "dns/dnssec.hpp"
#include "service/dnssvc.hpp"
#include "support/signed_dns.hpp"

#include "support/ninetest.hpp"

using namespace nine;
using namespace std::chrono_literals;
using dnssec::Validation;
using ninetest::code;

namespace {

int& failures = ninetest::Harness::instance().failures_ref();

std::string_view view(const std::vector<std::uint8_t>& data) {
  return {reinterpret_cast<const char*>(data.data()), data.size()};
}

std::uint16_t free_port() {
  for (int attempt = 0; attempt < 50; ++attempt) {
    const int udp = ::socket(AF_INET, SOCK_DGRAM, 0);
    const int tcp = ::socket(AF_INET, SOCK_STREAM, 0);
    socklen_t len = 0;
    auto ss = AddrPort::parse("127.0.0.1:0")->to_sockaddr(len);
    const bool udp_ok = ::bind(udp, reinterpret_cast<sockaddr*>(&ss), len) == 0;
    len = sizeof(ss);
    ::getsockname(udp, reinterpret_cast<sockaddr*>(&ss), &len);
    const bool tcp_ok = ::bind(tcp, reinterpret_cast<sockaddr*>(&ss), len) == 0;
    ::close(udp);
    ::close(tcp);
    const auto port = AddrPort::from_sockaddr(reinterpret_cast<const sockaddr*>(&ss), len).port;
    if (udp_ok && tcp_ok && port != 0) return port;
  }
  return 0;
}

class Client {
 public:
  explicit Client(const AddrPort& server, int type = SOCK_DGRAM) {
    fd_ = ::socket(AF_INET, type, 0);
    socklen_t len = 0;
    const auto ss = server.to_sockaddr(len);
    CHECK(::connect(fd_, reinterpret_cast<const sockaddr*>(&ss), len) == 0);
  }
  ~Client() { ::close(fd_); }
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;

  void send(const std::vector<std::uint8_t>& data) const {
    CHECK(::send(fd_, data.data(), data.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(data.size()));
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

class FakeUpstream {
 public:
  using Answer = std::function<std::optional<dns::Message>(const dns::Message&)>;

  explicit FakeUpstream(Answer answer) : answer_(std::move(answer)) {
    fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    socklen_t len = 0;
    auto ss = AddrPort::parse("127.0.0.1:0")->to_sockaddr(len);
    CHECK(::bind(fd_, reinterpret_cast<sockaddr*>(&ss), len) == 0);
    len = sizeof(ss);
    ::getsockname(fd_, reinterpret_cast<sockaddr*>(&ss), &len);
    addr_ = AddrPort::from_sockaddr(reinterpret_cast<sockaddr*>(&ss), len);
    thread_ = std::thread([this] { run(); });
  }
  ~FakeUpstream() {
    running_ = false;
    thread_.join();
    ::close(fd_);
  }

  [[nodiscard]] std::string address() const { return addr_.to_string(); }
  [[nodiscard]] int queries() const { return queries_.load(); }

 private:
  void run() {
    while (running_) {
      pollfd pfd{fd_, POLLIN, 0};
      if (::poll(&pfd, 1, 20) <= 0) continue;
      std::vector<std::uint8_t> buf(65535);
      sockaddr_storage peer{};
      socklen_t len = sizeof(peer);
      const ssize_t n =
          ::recvfrom(fd_, buf.data(), buf.size(), 0, reinterpret_cast<sockaddr*>(&peer), &len);
      if (n <= 0) continue;
      buf.resize(static_cast<std::size_t>(n));
      ++queries_;
      const auto query = dns::Message::parse(view(buf));
      if (!query) continue;
      auto response = answer_(*query);
      if (!response) continue;
      response->header.id = query->header.id;
      const auto wire = response->serialize().value();
      ::sendto(fd_, wire.data(), wire.size(), 0, reinterpret_cast<sockaddr*>(&peer), len);
    }
  }

  Answer answer_;
  int fd_ = -1;
  AddrPort addr_;
  std::atomic<bool> running_{true};
  std::atomic<int> queries_{0};
  std::thread thread_;
};

dnssvc::Config service_config(const FakeUpstream& upstream) {
  dnssvc::Config c;
  c.logger = Logger::discard();
  c.addresses = {AddrPort::parse("127.0.0.1:0").value()};
  c.upstream_servers = {upstream.address()};
  c.upstream_timeout = 1s;
  return c;
}

std::vector<std::uint8_t> query_wire(const std::string& name, dns::Type type = dns::Type::A,
                                     bool want_dnssec = false, bool cd = false) {
  auto query = dns::make_query(name, code(type), 0x1234);
  query.header.rd = true;
  query.header.cd = cd;
  if (want_dnssec) {
    query.edns = dns::Edns{};
    query.edns->flags = 0x8000;
  }
  return query.serialize().value();
}

void test_chain_validation() {
  ninetest::SignedDns tree;
  const std::vector<dnssec::TrustAnchor> anchors = {
      dnssec::parse_trust_anchor(tree.root.anchor()).value()};
  const auto check = [&](const dns::Message& msg) {
    return dnssec::validate_from_anchor(msg, anchors, tree.fetch());
  };
  const auto ask = [&](std::string_view name, dns::Type type) {
    return check(tree.answer(name, code(type)));
  };
  using enum dns::Type;

  CHECK(ask("www.signed.test.", A) == Validation::secure);
  CHECK(ask("signed.test.", DNSKEY) == Validation::secure);
  CHECK(ask("signed.test.", DS) == Validation::secure);
  CHECK(ask("www.unsigned.test.", A) == Validation::insecure);
  CHECK(ask("alias.signed.test.", A) == Validation::insecure);

  CHECK(ask("www.signed.test.", AAAA) == Validation::secure);
  CHECK(ask("nope.signed.test.", A) == Validation::secure);
  CHECK(ask("www.nsec3.test.", AAAA) == Validation::secure);
  CHECK(ask("www.opt.nsec3.test.", A) == Validation::insecure);
  CHECK(ask("unsigned.test.", DS) == Validation::secure);

  CHECK(ask("x.wild.signed.test.", A) == Validation::secure);
  auto msg = tree.answer("x.wild.signed.test.", code(A));
  msg.authorities.clear();
  CHECK(check(msg) == Validation::bogus);

  msg = tree.answer("www.signed.test.", code(A));
  msg.answers[0] = dns::make_a("www.signed.test.", *IpAddr::parse("203.0.113.66"), 300);
  CHECK(check(msg) == Validation::bogus);
  msg.answers.resize(1);
  CHECK(check(msg) == Validation::bogus);
  msg.answers =
      tree.nsec3_zone.sign({dns::make_a("www.signed.test.", *IpAddr::parse("203.0.113.66"), 300)});
  CHECK(check(msg) == Validation::bogus);
  msg.answers = ninetest::SignedZone("signed.test.")
                    .sign({dns::make_a("www.signed.test.", *IpAddr::parse("203.0.113.66"), 300)});
  CHECK(check(msg) == Validation::bogus);
  msg = tree.answer("www.signed.test.", code(A));
  msg.answers.clear();
  msg.set_rcode(3);
  CHECK(check(msg) == Validation::bogus);
  msg.authorities = tree.answer("nope.signed.test.", code(A)).authorities;
  CHECK(check(msg) == Validation::bogus);
  msg.set_rcode(0);
  msg.authorities = tree.test.nsec("signed.test.", "unsigned.test.", {NS, DS, RRSIG, NSEC});
  CHECK(check(msg) == Validation::bogus);
  for (const auto type : {NS, DNAME}) {
    msg = tree.answer("a.www.signed.test.", code(A));
    msg.set_rcode(3);
    msg.authorities = tree.signed_zone.nsec("www.signed.test.", "signed.test.", {type, RRSIG});
    ninetest::SignedDns forged = tree;
    forged.set("a.www.signed.test.", DS, {}, msg.authorities);
    CHECK(dnssec::validate_from_anchor(msg, anchors, forged.fetch()) == Validation::bogus);
  }

  msg = tree.answer("www.signed.test.", code(A));
  msg.questions[0].name = "www.nsec3.test.";
  CHECK(check(msg) == Validation::bogus);

  const std::vector<dnssec::TrustAnchor> other = {
      dnssec::parse_trust_anchor(tree.nsec3_zone.anchor()).value()};
  CHECK(dnssec::validate_from_anchor(tree.answer("www.signed.test.", code(A)), other,
                                     tree.fetch()) == Validation::insecure);
  CHECK(dnssec::validate_from_anchor(tree.answer("www.nsec3.test.", code(A)), other,
                                     tree.fetch()) == Validation::secure);
  const dnssec::RecordFetch failing = [](std::string_view, std::uint16_t) { return std::nullopt; };
  CHECK(dnssec::validate_from_anchor(tree.answer("www.signed.test.", code(A)), anchors, failing) ==
        Validation::indeterminate);

  for (const auto& line : dnssec::builtin_root_anchors()) {
    const auto anchor = dnssec::parse_trust_anchor(line);
    CHECK(anchor && anchor->ds && anchor->ds->digest.size() == 32);
  }
}

void test_service_dnssec() {
  ninetest::SignedDns tree;
  tree.set("forged.signed.test.", dns::Type::A,
           {dns::make_a("forged.signed.test.", *IpAddr::parse("203.0.113.66"), 300)});
  tree.set("forged.signed.test.", dns::Type::DS, {},
           tree.signed_zone.nsec("forged.signed.test.", "www.signed.test.", {dns::Type::A}));
  FakeUpstream upstream([&](const dns::Message& query) -> std::optional<dns::Message> {
    const auto& q = query.questions.front();
    return tree.answer(q.name, q.type);
  });

  auto conf = service_config(upstream);
  conf.cache_enabled = true;
  conf.cache_size = 65536;
  conf.dnssec_trust_anchors = {tree.root.anchor()};
  conf.dns64_prefixes = {*Prefix::parse("64:ff9b::/96")};
  conf.use_dns64 = true;
  const auto ask = [](dnssvc::Service& svc, const std::vector<std::uint8_t>& query) {
    const Client client(svc.config().addresses[0]);
    client.send(query);
    const auto raw = client.receive(3s);
    auto msg = dns::Message::parse(view(raw));
    CHECK(msg.has_value());
    return msg.value_or(dns::Message{});
  };

  {
    dnssvc::Service svc(conf);
    CHECK(svc.start().has_value());
    CHECK(ask(svc, query_wire("forged.signed.test")).answers.size() == 1);
    CHECK(svc.shutdown().has_value());
  }

  conf.dnssec_enabled = true;
  dnssvc::Service svc(conf);
  CHECK(svc.start().has_value());

  auto msg = ask(svc, query_wire("forged.signed.test"));
  CHECK(msg.rcode() == 2 && msg.answers.empty() && msg.header.id == 0x1234);
  msg = ask(svc, query_wire("forged.signed.test", dns::Type::A, true, true));
  CHECK(msg.rcode() == 0 && msg.answers.size() == 1 && !msg.header.ad);
  CHECK(ask(svc, query_wire("forged.signed.test")).rcode() == 2);

  msg = ask(svc, query_wire("www.signed.test"));
  CHECK(msg.rcode() == 0 && msg.answers.size() == 1 && !msg.header.ad && !msg.edns);
  const int before = upstream.queries();
  msg = ask(svc, query_wire("www.signed.test", dns::Type::A, true));
  CHECK(msg.rcode() == 0 && msg.answers.size() == 2 && msg.header.ad && msg.edns);
  CHECK(upstream.queries() == before);

  auto replay = query_wire("www.signed.test", dns::Type::A, true);
  replay.at(0) = 0xBE;
  replay.at(1) = 0xEF;
  const auto replayed = ask(svc, replay);
  CHECK(replayed.header.id == 0xBEEF && replayed.header.ad);
  CHECK(replayed.answers.size() == 2 && replayed.edns);
  CHECK(upstream.queries() == before);

  msg = ask(svc, query_wire("www.unsigned.test", dns::Type::A, true));
  CHECK(msg.rcode() == 0 && msg.answers.size() == 1 && !msg.header.ad);
  msg = ask(svc, query_wire("nope.signed.test", dns::Type::A, true));
  CHECK(msg.rcode() == 3 && msg.header.ad);

  msg = ask(svc, query_wire("www.signed.test", dns::Type::AAAA, true));
  CHECK(msg.answers.size() == 1 && msg.answers[0].type == code(dns::Type::AAAA) && !msg.header.ad);
  CHECK(svc.shutdown().has_value());

  conf.dnssec_trust_anchors = {"DS nonsense"};
  CHECK(!dnssvc::Service(conf).start().has_value());
}

void test_queue() {
  FakeUpstream upstream([](const dns::Message& query) -> std::optional<dns::Message> {
    const auto& q = query.questions.front();
    if (q.name.starts_with("slow")) return std::nullopt;
    dns::Message out;
    out.header.qr = true;
    out.questions = query.questions;
    out.answers = {dns::make_a(q.name, *IpAddr::parse("192.0.2.1"), 60)};
    return out;
  });
  auto conf = service_config(upstream);
  constexpr int kFlood = 80;

  const auto count_refused = [&](std::int64_t limit) {
    conf.queue_limit = limit;
    dnssvc::Service svc(conf);
    CHECK(svc.start().has_value());
    const Client client(svc.config().addresses[0]);
    for (int i = 0; i < kFlood; ++i) client.send(query_wire("slow.test"));
    int refused = 0;
    while (true) {
      const auto raw = client.receive(300ms);
      if (raw.empty()) break;
      const auto msg = dns::Message::parse(view(raw));
      CHECK(msg && msg->rcode() == 2 && msg->header.id == 0x1234);
      ++refused;
    }
    CHECK(svc.shutdown().has_value());
    return refused;
  };
  CHECK(count_refused(0) == 0);
  const int refused = count_refused(4);
  CHECK(refused > 0 && refused < kFlood);

  conf.queue_limit = 0;
  conf.addresses[0].port = free_port();
  dnssvc::Service svc(conf);
  CHECK(svc.start().has_value());
  const auto server = svc.config().addresses[0];
  const Client slow(server);
  for (int i = 0; i < 4; ++i) slow.send(query_wire("slow.test"));
  const Client idle(server, SOCK_STREAM);
  const Client fast(server);
  fast.send(query_wire("fast.test"));
  CHECK(!fast.receive(500ms).empty());
  CHECK(svc.shutdown().has_value());
}

void test_config() {
  constexpr std::string_view kBase =
      "dns:\n  addresses: [127.0.0.1:53]\n  upstream_dns: [1.1.1.1]\n{}"
      "log:\n  verbose: false\nschema_version: 35\n";
  const auto load = [&](std::string_view extra) {
    return configmgr::config_from_json(
        configmgr::parse_yaml(std::vformat(kBase, std::make_format_args(extra))));
  };
  const auto defaults = load("");
  CHECK(defaults && !defaults->dns.dnssec && defaults->dns.queue_limit == 0 &&
        defaults->validate());

  const auto conf = load("  dnssec: true\n  queue_limit: 500\n");
  CHECK(conf && conf->dns.dnssec && conf->dns.queue_limit == 500 && conf->validate());
  if (!conf) return;
  const auto again =
      configmgr::config_from_json(configmgr::parse_yaml(configmgr::dump_yaml(*conf)));
  CHECK(again && again->dns.dnssec && again->dns.queue_limit == 500);

  CHECK(!load("  queue_limit: -1\n")->validate());
  CHECK(!load("  dnssec_trust_anchors: ['DS x']\n")->validate());
  const auto with_http = load("http:\n  addresses: [127.0.0.1:3000]\n");
  CHECK(with_http && with_http->validate());
  if (with_http) CHECK(configmgr::dump_yaml(*with_http).find("http:") == std::string::npos);

  const auto path =
      std::filesystem::temp_directory_path() / std::format("nine-dnssvc-{}.yaml", ::getpid());
  const auto legacy_tmp = std::filesystem::path(path.string() + ".tmp");
  { std::ofstream sentinel(legacy_tmp); sentinel << "do not touch"; }
  CHECK(configmgr::write_config_file(path.string(), *conf).has_value());
  {
    std::ifstream in(legacy_tmp);
    std::string sentinel((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(sentinel == "do not touch");
  }
  std::error_code ec;
  const auto perms = std::filesystem::status(path, ec).permissions();
  CHECK(!ec && (perms & std::filesystem::perms::owner_read) != std::filesystem::perms::none &&
        (perms & std::filesystem::perms::owner_write) != std::filesystem::perms::none &&
        (perms & (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) ==
            std::filesystem::perms::none);
  std::filesystem::remove(legacy_tmp, ec);
  configmgr::ManagerConfig mc;
  mc.base_logger = Logger::discard();
  mc.logger = Logger::discard();
  mc.file_name = path.string();
  const auto mgr = configmgr::Manager::create(std::move(mc));
  CHECK(mgr.has_value());
  if (mgr) {
    auto live = (*mgr)->dns()->config();
    CHECK(live.dnssec_enabled && live.queue_limit == 500);
    live.dnssec_enabled = false;
    CHECK((*mgr)->update_dns(live).has_value());
    const auto saved = configmgr::read_config_file(path.string());
    CHECK(saved && !saved->dns.dnssec && saved->dns.queue_limit == 500);
    std::filesystem::remove(path);
    std::filesystem::create_directory(path);
    const auto previous = (*mgr)->dns();
    live.queue_limit = 123;
    CHECK(!(*mgr)->update_dns(live));
    CHECK((*mgr)->dns() == previous);
    CHECK((*mgr)->current_config().dns.queue_limit == 500);
  }
  std::filesystem::remove(path);
}

}

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
  NINE_CASE("test_chain_validation", test_chain_validation);
  NINE_CASE("test_service_dnssec", test_service_dnssec);
  NINE_CASE("test_queue", test_queue);
  NINE_CASE("test_config", test_config);
  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "all dnssvc tests passed\n";
  return 0;
}
