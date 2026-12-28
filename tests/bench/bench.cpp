
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "config/config.hpp"
#include "core/json.hpp"
#include "dns/dns.hpp"

namespace {

using Clock = std::chrono::steady_clock;

struct BenchResult {
  std::string name;
  std::uint64_t iterations = 0;
  std::chrono::nanoseconds total{0};

  [[nodiscard]] double nanos_per_op() const {
    return iterations == 0 ? 0 : static_cast<double>(total.count()) / static_cast<double>(iterations);
  }
  [[nodiscard]] double ops_per_sec() const {
    return nanos_per_op() == 0 ? 0 : 1e9 / nanos_per_op();
  }
};

template <typename F>
BenchResult run_bench(std::string name, std::uint64_t iterations, F&& f) {
  f();
  const auto start = Clock::now();
  for (std::uint64_t i = 0; i < iterations; ++i) f();
  const auto end = Clock::now();
  return BenchResult{std::move(name), iterations,
                     std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)};
}

std::vector<std::uint8_t> make_dns_response() {
  nine::dns::Message msg;
  msg.header.id = 1234;
  msg.header.qr = true;
  msg.header.rd = true;
  msg.header.ra = true;
  msg.add_question("example.com", 1);
  nine::dns::Record rr;
  rr.name = "example.com";
  rr.type = 1;
  rr.ttl = 60;
  rr.rdata = {1, 2, 3, 4};
  msg.add_answer(rr);
  auto wire = msg.serialize();
  return wire ? *wire : std::vector<std::uint8_t>{};
}

void print(const BenchResult& r) {
  std::cout << std::format("{:<34} {:>12.1f} ns/op {:>14.0f} ops/s  ({} iters)\n", r.name,
                           r.nanos_per_op(), r.ops_per_sec(), r.iterations);
}

}

int main(int argc, char** argv) {
  std::uint64_t mult = 1;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "-n" && i + 1 < argc) {
      mult = std::stoull(argv[++i]);
    } else {
      std::cerr << "usage: " << argv[0] << " [-n multiplier]\n";
      return 2;
    }
  }

  const auto wire = make_dns_response();
  const std::string_view wire_view(reinterpret_cast<const char*>(wire.data()), wire.size());
  const std::string config_text =
      "schema_version: 35\ndns:\n  addresses: [127.0.0.1:15353]\n"
      "  upstream_dns: [udp://1.1.1.1]\nlog:\n  verbose: false\n";
  const std::string json_text = R"({"a":[1,2.5,true,null,"s"]})";

  std::vector<BenchResult> results;
  results.push_back(run_bench("dns parse", 2000 * mult, [&] {
    auto msg = nine::dns::Message::parse(wire_view);
    if (!msg) std::abort();
  }));
  results.push_back(run_bench("dns serialize", 2000 * mult, [&] {
    auto msg = nine::dns::Message::parse(wire_view);
    if (!msg) std::abort();
    auto out = msg->serialize();
    if (!out) std::abort();
  }));
  results.push_back(run_bench("config parse", 200 * mult, [&] {
    auto tree = nine::configmgr::parse_yaml(config_text);
    if (!tree.is_object()) std::abort();
  }));
  results.push_back(run_bench("json parse", 2000 * mult, [&] {
    auto doc = nine::Json::parse(json_text);
    if (!doc.is_object()) std::abort();
  }));

  for (const auto& r : results) print(r);
  return 0;
}
