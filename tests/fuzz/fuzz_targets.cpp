
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "config/config.hpp"
#include "core/json.hpp"
#include "dns/dns.hpp"

namespace {

#ifndef NINE_FUZZ_LIBFUZZER
class Rng {
 public:
  explicit Rng(std::uint64_t seed) : state_(seed ? seed : 0x9e3779b97f4a7c15ULL) {}

  std::uint64_t next() {
    std::uint64_t x = state_;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    state_ = x;
    return x * 0x2545F4914F6CDD1DULL;
  }

  std::size_t below(std::size_t n) { return n == 0 ? 0 : static_cast<std::size_t>(next() % n); }

 private:
  std::uint64_t state_;
};

std::string mutate(const std::string& input, Rng& rng) {
  std::string out = input;
  const std::size_t edits = 1 + rng.below(4);
  for (std::size_t i = 0; i < edits; ++i) {
    switch (rng.below(6)) {
      case 0:
        if (!out.empty()) out[rng.below(out.size())] ^= static_cast<char>(1u << rng.below(8));
        break;
      case 1:
        if (!out.empty()) out[rng.below(out.size())] = static_cast<char>(rng.next());
        break;
      case 2:
        if (!out.empty()) out.resize(rng.below(out.size()));
        break;
      case 3:
        out.insert(rng.below(out.size() + 1), std::string(rng.below(8) + 1, static_cast<char>(rng.next())));
        break;
      case 4:
        if (!out.empty()) {
          const std::size_t start = rng.below(out.size());
          const std::size_t len = rng.below(out.size() - start) + 1;
          out += out.substr(start, len);
        }
        break;
      default:
        if (!out.empty()) {
          const std::size_t start = rng.below(out.size());
          const std::size_t len = std::min(out.size() - start, rng.below(8) + 1);
          out.erase(start, len);
        }
        break;
    }
  }
  return out;
}

std::vector<std::string> load_corpus(const std::string& name) {
  std::vector<std::string> out;
#ifdef NINE_SOURCE_DIR
  const std::filesystem::path dir =
      std::filesystem::path(NINE_SOURCE_DIR) / "tests" / "corpus" / name;
  std::error_code ec;
  if (std::filesystem::is_directory(dir, ec)) {
    for (const auto& ent : std::filesystem::directory_iterator(dir, ec)) {
      if (!ent.is_regular_file()) continue;
      std::ifstream f(ent.path(), std::ios::binary);
      std::ostringstream ss;
      ss << f.rdbuf();
      out.push_back(ss.str());
    }
  }
#endif
  return out;
}

#endif

struct Target {
  std::string name;
  std::vector<std::string> seeds;
  void (*run)(std::string_view);
};

std::vector<Target>& registry() {
  static std::vector<Target> targets;
  return targets;
}

void register_target(const char* name, std::vector<std::string> seeds, void (*run)(std::string_view)) {
  registry().push_back(Target{name, std::move(seeds), run});
}

#ifdef NINE_FUZZ_LIBFUZZER
void register_all_targets();

void ensure_targets_registered() {
  static const bool ready = [] {
    register_all_targets();
    return true;
  }();
  (void)ready;
}
#endif

template <typename F>
void guarded(F&& f) {
  try {
    f();
  } catch (const std::exception&) {
  }
}

void run_dns(std::string_view data) {
  guarded([data] { (void)nine::dns::Message::parse(data); });
}

void run_json(std::string_view data) {
  guarded([data] { (void)nine::Json::parse(data); });
}

void run_config(std::string_view data) {
  guarded([data] {
    const auto root = nine::configmgr::parse_yaml(data);
    (void)nine::configmgr::config_from_json(root);
  });
}

void register_all_targets() {
  std::vector<std::string> dns_seeds;
  {
    nine::dns::Message msg;
    msg.header.id = 1234;
    msg.header.qr = true;
    msg.add_question("example.com", 1);
    nine::dns::Record rr;
    rr.name = "example.com";
    rr.type = 1;
    rr.ttl = 60;
    rr.rdata = {1, 2, 3, 4};
    msg.add_answer(rr);
    if (auto wire = msg.serialize()) {
      dns_seeds.emplace_back(reinterpret_cast<const char*>(wire->data()), wire->size());
    }
  }

  register_target("dns", std::move(dns_seeds), run_dns);
  register_target("config",
                  {"schema_version: 35\ndns:\n  addresses: [127.0.0.1:15353]\n"
                   "  upstream_dns: [udp://1.1.1.1]\nlog:\n  verbose: false\n"},
                  run_config);
  register_target("json", {R"({"a":[1,2.5,true,null,"s"]})", "[]", "{}"}, run_json);
}

}

#ifndef NINE_FUZZ_LIBFUZZER
int main(int argc, char** argv) {
  register_all_targets();

  std::size_t iterations = 500;
  std::set<std::string> only;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "-n" && i + 1 < argc) {
      iterations = static_cast<std::size_t>(std::stoull(argv[++i]));
    } else if (!arg.starts_with("-")) {
      only.emplace(arg);
    } else {
      std::cerr << "usage: " << argv[0] << " [-n iterations] [target...]\n";
      return 2;
    }
  }

  std::size_t executed = 0;
  for (auto& target : registry()) {
    if (!only.empty() && !only.contains(target.name)) continue;
    auto corpus = target.seeds;
    for (auto& extra : load_corpus(target.name)) corpus.push_back(std::move(extra));

    Rng rng(std::hash<std::string>{}(target.name));
    for (const auto& seed : corpus) target.run(seed);
    for (std::size_t i = 0; i < iterations; ++i) {
      std::string input;
      if (corpus.empty()) {
        input.resize(rng.below(512));
        for (char& c : input) c = static_cast<char>(rng.next());
      } else {
        input = mutate(corpus[rng.below(corpus.size())], rng);
      }
      target.run(input);
      ++executed;
    }
    std::cout << std::format("fuzzed {} ({} seeds, {} iterations)\n", target.name,
                             corpus.size(), iterations);
  }
  if (only.empty()) {
    std::cout << std::format("fuzz drivers completed: {} inputs\n", executed);
    return 0;
  }
  return 0;
}
#endif

#ifdef NINE_FUZZ_LIBFUZZER
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  ensure_targets_registered();
  const std::string_view input(reinterpret_cast<const char*>(data), size);
  const auto run_one = [&input](Target& target) {
    try {
      guarded([&] { target.run(input); });
    } catch (...) {
    }
  };
#ifdef NINE_FUZZ_TARGET
  for (auto& target : registry()) {
    if (target.name == NINE_FUZZ_TARGET) {
      run_one(target);
      break;
    }
  }
#else
  for (auto& target : registry()) run_one(target);
#endif
  return 0;
}
#endif
