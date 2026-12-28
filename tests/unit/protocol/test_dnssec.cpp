
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "dns/dns.hpp"
#include "dns/dnssec.hpp"

#include "support/ninetest.hpp"

namespace {

using namespace nine;

std::chrono::system_clock::time_point vector_time(const dns::Message& msg) {
  std::uint64_t inception = UINT64_MAX;
  std::uint64_t expiration = 0;
  const auto scan = [&](const std::vector<dns::Record>& section) {
    for (const auto& rec : section) {
      if (rec.type != static_cast<std::uint16_t>(dns::Type::RRSIG) || rec.rdata.size() < 16) {
        continue;
      }
      const auto be32 = [&](std::size_t off) {
        return (static_cast<std::uint64_t>(rec.rdata[off]) << 24) |
               (static_cast<std::uint64_t>(rec.rdata[off + 1]) << 16) |
               (static_cast<std::uint64_t>(rec.rdata[off + 2]) << 8) |
               static_cast<std::uint64_t>(rec.rdata[off + 3]);
      };
      inception = std::min(inception, be32(12));
      expiration = std::max(expiration, be32(8));
    }
  };
  scan(msg.answers);
  scan(msg.authorities);
  scan(msg.additionals);
  if (inception > expiration) return std::chrono::system_clock::now();
  return std::chrono::system_clock::from_time_t(
      static_cast<std::time_t>((inception + expiration) / 2));
}

int& failures = ninetest::Harness::instance().failures_ref();

std::vector<std::uint8_t> hexdec(std::string_view in) {
  std::vector<std::uint8_t> out;
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (std::size_t i = 0; i + 1 < in.size(); i += 2) {
    const int hi = nibble(in[i]);
    const int lo = nibble(in[i + 1]);
    if (hi < 0 || lo < 0) return out;
    out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
  }
  return out;
}

void test_denial_vectors() {
  const std::string path = std::string(NINE_SOURCE_DIR) + "/tests/testdata/dnssec_denial.txt";
  std::ifstream in(path);
  if (!in) {
    std::cerr << "cannot open " << path << "\n";
    ++failures;
    return;
  }
  std::string line;
  int cases = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line.starts_with("==")) continue;
    const auto space = line.find(' ');
    if (space == std::string::npos) continue;
    const std::string expect = line.substr(0, space);
    const auto wire = hexdec(line.substr(space + 1));
    if (wire.empty()) continue;
    const std::string_view data(reinterpret_cast<const char*>(wire.data()), wire.size());
    auto msg = dns::Message::parse(data);
    CHECK(msg.has_value());
    if (!msg) continue;
    const auto got =
        std::string(dnssec::validation_name(dnssec::validate_denial(*msg, {}, vector_time(*msg))));
    CHECK_EQ(expect, got);
    std::vector<dnssec::TrustAnchor> anchors;
    for (const auto& r : msg->additionals) {
      if (auto k = dnssec::parse_dnskey(r); k) {
        anchors.push_back(dnssec::TrustAnchor{std::nullopt, *k});
      }
    }
    if (!anchors.empty()) {
      const auto chained = std::string(
          dnssec::validation_name(dnssec::validate_chain(*msg, anchors, vector_time(*msg))));
      CHECK_EQ(expect, chained);
    }
    ++cases;
  }
  CHECK(cases >= 15);
}

}  // namespace

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
  NINE_CASE("test_denial_vectors", test_denial_vectors);
  if (failures == 0) {
    std::cout << "dnssec tests passed\n";
    return 0;
  }
  std::cerr << failures << " dnssec test(s) failed\n";
  return 1;
}
