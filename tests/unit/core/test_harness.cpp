
#include <atomic>
#include <chrono>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>
#include <thread>

#include "support/ninetest.hpp"

using namespace std::chrono_literals;

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
  auto& h = ninetest::Harness::instance();

  bool ran_assertions = false;
  bool ran_tempdir = false;
  bool ran_wait = false;
  bool ran_hosts = false;

  NINE_CASE("checks", [&] {
    ran_assertions = true;
    CHECK(true);
    CHECK_EQ(2 + 2, 4);
    CHECK(false);
    bool caught = false;
    try {
      REQUIRE(false);
    } catch (const ninetest::Harness::RequireFailed&) {
      caught = true;
    }
    CHECK(caught);
    bool caught_eq = false;
    try {
      REQUIRE_EQ(1, 2);
    } catch (const ninetest::Harness::RequireFailed&) {
      caught_eq = true;
    }
    CHECK(caught_eq);
  });

  NINE_CASE("tempdir", [&] {
    ran_tempdir = true;
    std::filesystem::path p;
    {
      ninetest::ScopedTempDir dir("ninetest-harness-");
      p = dir.path();
      CHECK(std::filesystem::is_directory(p));
      const auto f = dir / "sample.txt";
      ninetest::write_file(f.string(), "hello");
      CHECK(std::filesystem::exists(f));
    }
    CHECK(!std::filesystem::exists(p));
  });

  NINE_CASE("wait_until", [&] {
    ran_wait = true;
    std::atomic<bool> ready{false};
    std::thread t([&] {
      std::this_thread::sleep_for(20ms);
      ready.store(true);
    });
    CHECK(ninetest::wait_until([&] { return ready.load(); }, 500ms));
    t.join();
    CHECK(!ninetest::wait_until([] { return false; }, 20ms));
  });

  NINE_CASE("host_to_ips", [&] {
    ran_hosts = true;
    const auto ips = ninetest::host_to_ips("example.org");
    CHECK(ips.first.valid && !ips.first.is_v6);
    CHECK(ips.second.valid && ips.second.is_v6);
  });

  CHECK(ran_assertions == h.should_run("checks"));
  CHECK(ran_tempdir == h.should_run("tempdir"));
  CHECK(ran_wait == h.should_run("wait_until"));
  CHECK(ran_hosts == h.should_run("host_to_ips"));
  const int failures = h.failures();
  const int expected = ran_assertions ? 3 : 0;
  if (failures != expected) {
    std::cerr << "unexpected failure count: " << failures << " (want " << expected << ")\n";
    return 1;
  }
  std::cout << "harness tests passed\n";
  return 0;
}
