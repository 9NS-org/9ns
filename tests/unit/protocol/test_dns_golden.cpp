
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "dns/dns.hpp"

#include "support/ninetest.hpp"

namespace {

using namespace nine;

int& failures = ninetest::Harness::instance().failures_ref();

struct Vector {
  std::string name;
  bool compressed = false;
  std::vector<std::uint8_t> wire;
};

std::vector<std::uint8_t> from_hex(const std::string& hex) {
  std::vector<std::uint8_t> out;
  out.reserve(hex.size() / 2);
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    const unsigned int v = std::stoul(hex.substr(i, 2), nullptr, 16);
    out.push_back(static_cast<std::uint8_t>(v));
  }
  return out;
}

std::string to_hex(const std::vector<std::uint8_t>& data) {
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (auto b : data) out << std::setw(2) << static_cast<unsigned int>(b);
  return out.str();
}

bool same_records(const std::vector<dns::Record>& a, const std::vector<dns::Record>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (dns::Message::normalize_name(a[i].name) != dns::Message::normalize_name(b[i].name)) {
      return false;
    }
    if (a[i].type != b[i].type || a[i].cls != b[i].cls) return false;
    if (a[i].type == 41) continue;
    if (a[i].rdata != b[i].rdata) return false;
  }
  return true;
}

void check_vector(const Vector& v) {
  auto parsed = dns::Message::parse(
      std::string_view(reinterpret_cast<const char*>(v.wire.data()), v.wire.size()));
  if (!parsed) {
    std::cerr << "FAIL parse " << v.name << ": " << parsed.error() << "\n";
    ++failures;
    return;
  }
  auto serialized = parsed->serialize(65535, false);
  if (!serialized) {
    std::cerr << "FAIL serialize " << v.name << ": " << serialized.error() << "\n";
    ++failures;
    return;
  }
  auto reparsed = dns::Message::parse(
      std::string_view(reinterpret_cast<const char*>(serialized->data()), serialized->size()));
  if (!reparsed) {
    std::cerr << "FAIL reparse " << v.name << ": " << reparsed.error() << "\n";
    ++failures;
    return;
  }
  CHECK(reparsed->header.id == parsed->header.id);
  CHECK(reparsed->header.qr == parsed->header.qr);
  CHECK(reparsed->header.rd == parsed->header.rd);
  CHECK(reparsed->header.ra == parsed->header.ra);
  CHECK(reparsed->header.rcode == parsed->header.rcode);
  CHECK(reparsed->questions.size() == parsed->questions.size());
  CHECK(same_records(reparsed->answers, parsed->answers));
  CHECK(same_records(reparsed->authorities, parsed->authorities));
  CHECK(same_records(reparsed->additionals, parsed->additionals));

  auto compressed = parsed->serialize();
  if (!compressed) {
    std::cerr << "FAIL serialize-compressed " << v.name << "\n";
    ++failures;
    return;
  }
  auto cparse = dns::Message::parse(
      std::string_view(reinterpret_cast<const char*>(compressed->data()), compressed->size()));
  if (!cparse) {
    std::cerr << "FAIL reparse-compressed " << v.name << "\n";
    ++failures;
    return;
  }
  CHECK(same_records(cparse->answers, parsed->answers));
  CHECK(same_records(cparse->authorities, parsed->authorities));
  CHECK(same_records(cparse->additionals, parsed->additionals));

  if (!v.compressed) {
    const std::string got = to_hex(*serialized);
    const std::string want = to_hex(v.wire);
    if (got != want) {
      std::cerr << "FAIL bytes " << v.name << "\n  want " << want << "\n  got  " << got << "\n";
      ++failures;
    }
  }

  if (v.name == "query-edns") {
    CHECK(parsed->edns.has_value());
    CHECK(parsed->edns && parsed->edns->udp_size == 1232);
    CHECK(parsed->edns && (parsed->edns->flags & 0x8000u) != 0);
    CHECK(parsed->edns && !parsed->edns->data.empty());
    CHECK(parsed->questions.size() == 1);
    CHECK(parsed->questions[0].type == static_cast<std::uint16_t>(dns::Type::A));
  } else if (v.name == "query-edns-ecs6") {
    CHECK(parsed->edns.has_value());
    CHECK(parsed->edns && parsed->edns->udp_size == 4096);
    CHECK(parsed->questions.size() == 1);
    CHECK(parsed->questions[0].type == static_cast<std::uint16_t>(dns::Type::AAAA));
  } else if (v.name == "response-basic") {
    CHECK(parsed->header.qr);
    CHECK(parsed->answers.size() == 8);
    CHECK(parsed->additionals.size() == 1);
    auto a = dns::record_a(parsed->answers[0]);
    CHECK(a && a->to_string() == "192.0.2.10");
    auto aaaa = dns::record_aaaa(parsed->answers[2]);
    CHECK(aaaa && aaaa->to_string() == "2001:db8::10");
    CHECK(dns::record_name_target(parsed->answers[3]) ==
          std::optional<std::string>("www.example.com"));
    auto txt = dns::record_txt_text(parsed->answers[7]);
    CHECK(txt && *txt == "hello worldsecond");
  } else if (v.name == "response-mail") {
    CHECK(parsed->answers.size() == 6);
    CHECK(parsed->answers[0].type == static_cast<std::uint16_t>(dns::Type::MX));
    CHECK(parsed->answers[2].type == static_cast<std::uint16_t>(dns::Type::SRV));
    CHECK(parsed->answers[3].type == static_cast<std::uint16_t>(dns::Type::SOA));
    CHECK(parsed->answers[4].type == static_cast<std::uint16_t>(dns::Type::CAA));
    CHECK(parsed->answers[5].type == static_cast<std::uint16_t>(dns::Type::NAPTR));
  } else if (v.name == "response-dnssec") {
    CHECK(parsed->answers.size() == 6);
    CHECK(parsed->answers[0].type == static_cast<std::uint16_t>(dns::Type::DNSKEY));
    CHECK(parsed->answers[1].type == static_cast<std::uint16_t>(dns::Type::DS));
    CHECK(parsed->answers[2].type == static_cast<std::uint16_t>(dns::Type::RRSIG));
    CHECK(parsed->answers[3].type == static_cast<std::uint16_t>(dns::Type::NSEC));
    CHECK(parsed->answers[4].type == static_cast<std::uint16_t>(dns::Type::NSEC3));
    CHECK(parsed->answers[5].type == static_cast<std::uint16_t>(dns::Type::NSEC3PARAM));
  } else if (v.name == "response-svcb-unknown") {
    CHECK(parsed->answers.size() == 4);
    CHECK(parsed->answers[0].type == static_cast<std::uint16_t>(dns::Type::HTTPS));
    CHECK(parsed->answers[1].type == static_cast<std::uint16_t>(dns::Type::SVCB));
    CHECK(parsed->answers[2].type == 65280);
    CHECK(parsed->answers[3].type == static_cast<std::uint16_t>(dns::Type::TLSA));
  } else if (v.name == "response-nxdomain") {
    CHECK(parsed->header.rcode == 3);
    CHECK(parsed->authorities.size() == 2);
    CHECK(parsed->answers.empty());
  } else if (v.name == "response-compressed") {
    CHECK(v.compressed);
    CHECK(parsed->answers.size() == 4);
    CHECK(parsed->additionals.size() == 1);
    auto a = dns::record_a(parsed->answers[1]);
    CHECK(a && a->to_string() == "192.0.2.1");
  }
}

}

int main(int argc, char** argv) {
  ninetest::Harness::instance().parse_args(argc, argv);
#ifdef NINE_SOURCE_DIR
  const std::string path = std::string(NINE_SOURCE_DIR) + "/tests/testdata/dns_golden.txt";
#else
  const std::string path = "tests/testdata/dns_golden.txt";
#endif
  std::ifstream in(path);
  if (!in) {
    std::cerr << "cannot open " << path << "\n";
    return 1;
  }
  std::string line;
  std::vector<Vector> vectors;
  while (std::getline(in, line)) {
    if (line.starts_with("== ")) {
      std::istringstream iss(line.substr(3));
      Vector v;
      int comp = 0;
      iss >> v.name >> comp;
      v.compressed = comp != 0;
      vectors.push_back(std::move(v));
    } else if (line.starts_with("HEX ")) {
      if (vectors.empty()) continue;
      vectors.back().wire = from_hex(line.substr(4));
    }
  }
  if (vectors.size() < 8) {
    std::cerr << "unexpected vector count: " << vectors.size() << "\n";
    return 1;
  }
  for (const auto& v : vectors) check_vector(v);

  for (const auto& v : vectors) {
    for (std::size_t cut : {std::size_t{1}, v.wire.size() / 2, v.wire.size() - 1}) {
      const std::string_view sv(reinterpret_cast<const char*>(v.wire.data()), cut);
      (void)dns::Message::parse(sv);
    }
  }
  {
    std::string garbage(3, '\xff');
    CHECK(!dns::Message::parse(garbage).has_value());
    std::string empty;
    CHECK(!dns::Message::parse(empty).has_value());
  }

  {
    std::string long_name;
    for (int i = 0; i < 5; ++i) {
      long_name.push_back(static_cast<char>(63));
      long_name.append(63, 'a');
    }
    long_name.push_back(0);
    std::size_t off = 0;
    CHECK(!dns::decode_name(long_name, off).has_value());

    std::string msg(12, '\0');
    msg[4] = 0xFF;
    msg[5] = 0xFF;
    CHECK(!dns::Message::parse(msg).has_value());

    std::string huge(65536, '\0');
    CHECK(!dns::Message::parse(huge).has_value());
  }

  {
    std::string forward(18, '\0');
    forward[5] = 1;
    forward[12] = static_cast<char>(0xC0);
    forward[13] = 14;
    auto res = dns::Message::parse(forward);
    CHECK(!res.has_value());
    CHECK_EQ(res.error(), std::string("dns: compression pointer not backward"));

    std::string backward(27, '\0');
    backward[5] = 2;
    backward[12] = 3;
    backward[13] = 'w';
    backward[14] = 'w';
    backward[15] = 'w';
    backward[16] = 0;
    backward[17] = 0;
    backward[18] = 1;
    backward[19] = 0;
    backward[20] = 1;
    backward[21] = static_cast<char>(0xC0);
    backward[22] = 12;
    auto ok = dns::Message::parse(backward);
    CHECK(ok.has_value());
    if (ok) {
      CHECK_EQ(ok->questions.size(), std::size_t{2});
      if (ok->questions.size() == 2) CHECK_EQ(ok->questions[1].name, std::string("www"));
    }
  }

  {
    dns::Message m;
    dns::Question q;
    q.type = 1;
    q.cls = 1;
    q.name = std::string(64, 'a') + ".example";
    m.questions.push_back(q);
    auto wire = m.serialize();
    CHECK(!wire.has_value());
    CHECK_EQ(wire.error(), std::string("dns: invalid question name"));

    std::string long_labels;
    for (int i = 0; i < 4; ++i) {
      long_labels.append(63, static_cast<char>('a' + i));
      long_labels.push_back('.');
    }
    m.questions[0].name = long_labels;
    auto too_long = m.serialize();
    CHECK(!too_long.has_value());
    CHECK_EQ(too_long.error(), std::string("dns: name too long"));
  }

  if (failures == 0) std::cout << "dns golden tests passed\n";
  return failures == 0 ? 0 : 1;
}
