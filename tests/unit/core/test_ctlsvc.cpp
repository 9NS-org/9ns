#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

#include "config/config.hpp"
#include "config/configmgr.hpp"
#include "core/json.hpp"
#include "service/ctlsvc.hpp"
#include "support/ninetest.hpp"

using namespace nine;

namespace {

int& failures = ninetest::Harness::instance().failures_ref();

const char* kConfig = R"(schema_version: 35
dns:
  addresses: [127.0.0.1:0]
  upstream_dns: [udp://127.0.0.1:53]
  ratelimit: 0
  cache_size: 0
log:
  verbose: false
)";

void write_config(const std::filesystem::path& path, std::string_view text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

std::unique_ptr<configmgr::Manager> make_manager(const std::string& config_path) {
  configmgr::ManagerConfig mc;
  mc.base_logger = Logger::discard();
  mc.logger = Logger::discard();
  mc.file_name = config_path;
  mc.start = std::chrono::system_clock::now();
  auto mgr = configmgr::Manager::create(std::move(mc));
  REQUIRE(mgr.has_value());
  return std::move(*mgr);
}

void test_socket_path() {
  CHECK(ctlsvc::socket_path_for_config("/var/lib/9ns-personal/config.yaml") ==
        "/var/lib/9ns-personal/control.sock");
  CHECK(ctlsvc::socket_path_for_config("config.yaml") == "control.sock");
  CHECK(ctlsvc::socket_path_for_config("/tmp/x.yaml") == "/tmp/control.sock");
}

void test_make_request() {
  auto health = ctlsvc::make_request("health", "");
  REQUIRE(health.has_value());
  {
    auto doc = Json::parse(*health);
    CHECK(doc.at("op").as_string() == "health");
    CHECK(doc.find("value") == nullptr);
  }
  auto patch = ctlsvc::make_request("settings.patch_dns", R"({"ratelimit": 12})");
  REQUIRE(patch.has_value());
  {
    auto doc = Json::parse(*patch);
    CHECK(doc.at("op").as_string() == "settings.patch_dns");
    CHECK(doc.at("value").at("ratelimit").as_int() == 12);
    CHECK(patch->find('\n') == std::string::npos);
  }
  CHECK(!ctlsvc::make_request("settings.patch_dns", "{"));
  auto blank = ctlsvc::make_request("health", " \n");
  REQUIRE(blank.has_value());
  CHECK(Json::parse(*blank).find("value") == nullptr);
}

void test_service_roundtrip() {
  ninetest::ScopedTempDir dir("nine-ctlsvc-");
  const auto config_path = dir / "config.yaml";
  write_config(config_path, kConfig);
  auto manager = make_manager(config_path.string());
  const std::string socket_path = ctlsvc::socket_path_for_config(config_path.string());

  ctlsvc::Config c;
  c.logger = Logger::discard();
  c.socket_path = socket_path;
  c.manager = manager.get();
  c.start = std::chrono::system_clock::now();
  {
    ctlsvc::Service service(std::move(c));
    REQUIRE(service.start().has_value());

    auto health = ctlsvc::request(socket_path, R"({"op":"health"})");
    REQUIRE(health.has_value());
    CHECK(Json::parse(*health).at("ok").as_bool());

    auto info = ctlsvc::request(socket_path, R"({"op":"info"})");
    REQUIRE(info.has_value());
    {
      auto doc = Json::parse(*info);
      CHECK(doc.at("os").as_string() == "linux");
      CHECK(doc.at("version").is_string());
      CHECK(doc.at("start").is_number());
      CHECK(doc.at("arch").is_string());
      CHECK(doc.at("channel").is_string());
    }

    auto settings = ctlsvc::request(socket_path, R"({"op":"settings.get"})");
    REQUIRE(settings.has_value());
    {
      auto doc = Json::parse(*settings);
      CHECK(doc.find("http") == nullptr);
      CHECK(doc.at("dns").at("ratelimit").as_int() == 0);
      CHECK(doc.at("dns").at("upstream_servers").as_array().size() == 1);
    }

    auto patch = ctlsvc::request(
        socket_path,
        R"({"op":"settings.patch_dns","value":{"ratelimit":12,"cache_size":4096,"dnssec":true}})");
    REQUIRE(patch.has_value());
    {
      auto doc = Json::parse(*patch);
      CHECK(doc.find("msg") == nullptr);
      CHECK(doc.at("dns").at("ratelimit").as_int() == 12);
      CHECK(doc.at("dns").at("cache_size").as_int() == 4096);
      CHECK(doc.at("dns").at("dnssec").as_bool());
    }
    auto saved = configmgr::read_config_file(config_path.string());
    REQUIRE(saved.has_value());
    CHECK(saved->dns.ratelimit == 12 && saved->dns.cache_size == 4096 && saved->dns.dnssec);

    auto rejected = ctlsvc::request(
        socket_path,
        R"({"op":"settings.patch_dns","value":{"upstream_servers":["tls://1.1.1.1"]}})");
    REQUIRE(rejected.has_value());
    {
      auto doc = Json::parse(*rejected);
      CHECK(doc.find("msg") != nullptr);
      CHECK(doc.at("msg").as_string().find("unsupported upstream scheme") != std::string::npos);
    }
    auto after = ctlsvc::request(socket_path, R"({"op":"settings.get"})");
    REQUIRE(after.has_value());
    CHECK(Json::parse(*after).at("dns").at("ratelimit").as_int() == 12);

    auto unknown = ctlsvc::request(socket_path, R"({"op":"nope"})");
    REQUIRE(unknown.has_value());
    CHECK(Json::parse(*unknown).at("msg").as_string().find("unknown operation") != std::string::npos);

    auto malformed = ctlsvc::request(socket_path, "{");
    REQUIRE(malformed.has_value());
    CHECK(Json::parse(*malformed).find("msg") != nullptr);
  }
  CHECK(!std::filesystem::exists(socket_path));
}

void test_stale_socket_and_duplicate() {
  ninetest::ScopedTempDir dir("nine-ctlsvc-");
  const auto config_path = dir / "config.yaml";
  write_config(config_path, kConfig);
  auto manager = make_manager(config_path.string());
  const std::string with_http =
      std::string(kConfig) + "http:\n  addresses: [127.0.0.1:3000]\n";
  const auto ignored = configmgr::config_from_json(configmgr::parse_yaml(with_http));
  CHECK(ignored && ignored->validate());
  if (ignored) CHECK(configmgr::dump_yaml(*ignored).find("http:") == std::string::npos);
  const std::string socket_path = ctlsvc::socket_path_for_config(config_path.string());

  // Create a dead socket file to simulate a crashed daemon.
  {
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    REQUIRE(fd >= 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, socket_path.data(), socket_path.size());
    REQUIRE(::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
    ::close(fd);
  }

  ctlsvc::Config first;
  first.socket_path = socket_path;
  first.manager = manager.get();
  first.start = std::chrono::system_clock::now();
  auto service = std::make_unique<ctlsvc::Service>(std::move(first));
  REQUIRE(service->start().has_value());

  ctlsvc::Config second;
  second.socket_path = socket_path;
  second.manager = manager.get();
  second.start = std::chrono::system_clock::now();
  ctlsvc::Service duplicate(std::move(second));
  auto duplicate_result = duplicate.start();
  CHECK(!duplicate_result.has_value());
  if (!duplicate_result) {
    CHECK(duplicate_result.error().find("already in use") != std::string::npos);
  }
  CHECK(service->shutdown().has_value());
  CHECK(!std::filesystem::exists(socket_path));

  ctlsvc::Config no_manager;
  no_manager.socket_path = (dir / "other.sock").string();
  ctlsvc::Service missing(std::move(no_manager));
  auto missing_result = missing.start();
  CHECK(!missing_result.has_value());
  if (!missing_result) {
    CHECK(missing_result.error().find("config manager") != std::string::npos);
  }
}

}  // namespace

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
  NINE_CASE("test_socket_path", test_socket_path);
  NINE_CASE("test_make_request", test_make_request);
  NINE_CASE("test_service_roundtrip", test_service_roundtrip);
  NINE_CASE("test_stale_socket_and_duplicate", test_stale_socket_and_duplicate);
  if (failures != 0) {
    std::cerr << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "all ctlsvc tests passed\n";
  return 0;
}
