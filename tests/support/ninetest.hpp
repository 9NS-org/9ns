#pragma once


#include <openssl/evp.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <format>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "dns/dns.hpp"
#include "core/net.hpp"

namespace ninetest {

template <typename T>
concept Printable = requires(std::ostream& os, const T& v) { os << v; };

class Harness {
 public:
  static Harness& instance() {
    static Harness h;
    return h;
  }

  void parse_args(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
      std::string_view arg = argv[i];
      if (arg == "--filter" && i + 1 < argc) {
        filter_ = argv[++i];
      } else if (arg.starts_with("--filter=")) {
        filter_ = arg.substr(9);
      }
    }
  }

  [[nodiscard]] bool should_run(std::string_view name) const {
    return filter_.empty() || name.find(filter_) != std::string_view::npos;
  }

  template <typename T>
  void check(T&& ok, std::string_view expr, const char* file, int line) {
    if (static_cast<bool>(ok)) return;
    std::cerr << "FAIL " << file << ":" << line << ": " << expr << "\n";
    std::lock_guard lock(mutex_);
    ++failures_;
  }

  template <typename T>
  void require(T&& ok, std::string_view expr, const char* file, int line) {
    if (static_cast<bool>(ok)) return;
    std::cerr << "REQUIRE " << file << ":" << line << ": " << expr << "\n";
    {
      std::lock_guard lock(mutex_);
      ++failures_;
    }
    throw RequireFailed{};
  }

  template <typename A, typename B>
  void check_eq(const A& want, const B& got, const char* expr, const char* file, int line) {
    if (want == got) return;
    std::cerr << "FAIL " << file << ":" << line << ": " << expr;
    if constexpr (Printable<A> && Printable<B>) {
      std::cerr << " (want " << want << ", got " << got << ")";
    }
    std::cerr << "\n";
    std::lock_guard lock(mutex_);
    ++failures_;
  }

  template <typename A, typename B>
  void require_eq(const A& want, const B& got, const char* expr, const char* file, int line) {
    if (want == got) return;
    std::cerr << "REQUIRE " << file << ":" << line << ": " << expr;
    if constexpr (Printable<A> && Printable<B>) {
      std::cerr << " (want " << want << ", got " << got << ")";
    }
    std::cerr << "\n";
    {
      std::lock_guard lock(mutex_);
      ++failures_;
    }
    throw RequireFailed{};
  }

  [[nodiscard]] int failures() const {
    std::lock_guard lock(mutex_);
    return failures_;
  }

  [[nodiscard]] int& failures_ref() noexcept { return failures_; }

  void run_case(std::string_view name, const std::function<void()>& fn) {
    if (!should_run(name)) return;
    try {
      fn();
    } catch (const RequireFailed&) {
    }
  }

  struct RequireFailed {};

 private:
  mutable std::mutex mutex_;
  int failures_ = 0;
  std::string filter_;
};

template <typename Pred>
bool wait_until(Pred&& cond, std::chrono::milliseconds timeout,
                std::chrono::milliseconds step = std::chrono::milliseconds(5)) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (cond()) return true;
    std::this_thread::sleep_for(step);
  }
  return cond();
}

class ScopedTempDir {
 public:
  explicit ScopedTempDir(std::string_view prefix = "ninetest-") {
    static std::atomic<unsigned> counter{0};
    path_ = std::filesystem::temp_directory_path() /
            std::format("{}{}-{}", prefix, ::getpid(), counter.fetch_add(1));
    std::filesystem::create_directories(path_);
  }
  ~ScopedTempDir() { std::error_code ec; std::filesystem::remove_all(path_, ec); }
  ScopedTempDir(const ScopedTempDir&) = delete;
  ScopedTempDir& operator=(const ScopedTempDir&) = delete;

  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
  [[nodiscard]] std::string string() const { return path_.string(); }
  [[nodiscard]] std::filesystem::path operator/(std::string_view part) const { return path_ / part; }

 private:
  std::filesystem::path path_;
};

#ifndef CHECK
#define CHECK(cond) ::ninetest::Harness::instance().check((cond), #cond, __FILE__, __LINE__)
#endif
#ifndef REQUIRE
#define REQUIRE(cond) ::ninetest::Harness::instance().require((cond), #cond, __FILE__, __LINE__)
#endif
#ifndef CHECK_EQ
#define CHECK_EQ(want, got) \
  ::ninetest::Harness::instance().check_eq((want), (got), #want " == " #got, __FILE__, __LINE__)
#endif
#ifndef REQUIRE_EQ
#define REQUIRE_EQ(want, got) \
  ::ninetest::Harness::instance().require_eq((want), (got), #want " == " #got, __FILE__, __LINE__)
#endif
#define NINE_CASE(name, fn) ::ninetest::Harness::instance().run_case((name), (fn))

inline constexpr std::string_view kReqHost = "www.host.example";
inline constexpr std::string_view kReqFqdn = "www.host.example.";

inline std::pair<nine::IpAddr, nine::IpAddr> host_to_ips(std::string_view host) {
  unsigned char hash[EVP_MAX_MD_SIZE];
  unsigned int len = 0;
  EVP_Digest(host.data(), host.size(), hash, &len, EVP_sha256(), nullptr);

  nine::IpAddr v4{};
  v4.is_v6 = false;
  v4.valid = true;
  for (int i = 0; i < 4; ++i) v4.bytes[static_cast<std::size_t>(i)] = hash[i];

  nine::IpAddr v6{};
  v6.is_v6 = true;
  v6.valid = true;
  for (int i = 0; i < 16; ++i) {
    v6.bytes[static_cast<std::size_t>(i)] = hash[4 + i];
  }
  return {v4, v6};
}

inline void write_file(const std::string& filename, std::string_view data) {
  std::ofstream out(filename, std::ios::binary | std::ios::trunc);
  if (!out) throw std::runtime_error("ninetest: writing " + filename);
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

inline std::optional<nine::dns::Message> matched_response(const nine::dns::Message& req,
                                                         std::uint16_t qt,
                                                         std::string_view target,
                                                         std::string_view answer) {
  if (req.questions.size() != 1) throw std::invalid_argument("ninetest: bad req");
  nine::dns::Message resp;
  resp.header.id = req.header.id;
  resp.header.qr = true;
  resp.header.rd = req.header.rd;
  resp.header.ra = true;
  resp.questions = req.questions;

  const auto& q = req.questions.front();
  const std::string targ = nine::dns::Message::normalize_name(target);
  if (q.cls != nine::dns::kClassIN || q.type != qt ||
      nine::dns::Message::normalize_name(q.name) != targ) {
    return std::nullopt;
  }
  constexpr std::uint32_t kTtl = 60;
  switch (qt) {
    case static_cast<std::uint16_t>(nine::dns::Type::A): {
      auto ip = nine::IpAddr::parse(answer);
      if (!ip || ip->is_v6) throw std::invalid_argument("ninetest: bad A answer");
      resp.answers.push_back(nine::dns::make_a(targ, *ip, kTtl));
      break;
    }
    case static_cast<std::uint16_t>(nine::dns::Type::AAAA): {
      auto ip = nine::IpAddr::parse(answer);
      if (!ip || !ip->is_v6) throw std::invalid_argument("ninetest: bad AAAA answer");
      resp.answers.push_back(nine::dns::make_aaaa(targ, *ip, kTtl));
      break;
    }
    case static_cast<std::uint16_t>(nine::dns::Type::PTR):
      resp.answers.push_back(nine::dns::make_ptr(targ, std::string(answer), kTtl));
      break;
    default:
      throw std::invalid_argument("ninetest: bad question type");
  }
  return resp;
}

}
