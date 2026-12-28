#include "config/config.hpp"

#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

#include "core/json_codec.hpp"
#include "dns/dnssec.hpp"
#include "util/renameio.hpp"
#include "util/stringutil.hpp"

namespace nine::configmgr {

namespace {

std::string unquote(std::string_view s) {
  s = stringutil::trim_space(s);
  if (s.size() >= 2 && s.front() == '\'' && s.back() == '\'') {
    std::string out;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
      if (s[i] == '\'' && i + 2 < s.size() && s[i + 1] == '\'') {
        out.push_back('\'');
        ++i;
      } else {
        out.push_back(s[i]);
      }
    }
    return out;
  }
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
    std::string out;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
      if (s[i] == '\\' && i + 2 < s.size()) {
        const char c = s[++i];
        switch (c) {
          case 'n':
            out.push_back('\n');
            break;
          case 't':
            out.push_back('\t');
            break;
          case 'r':
            out.push_back('\r');
            break;
          default:
            out.push_back(c);
            break;
        }
      } else {
        out.push_back(s[i]);
      }
    }
    return out;
  }
  return std::string(s);
}

Json parse_scalar(std::string_view s) {
  s = stringutil::trim_space(s);
  if (s.empty()) return Json(nullptr);
  if (s == "null" || s == "~") return Json(nullptr);
  if (s == "true") return Json(true);
  if (s == "false") return Json(false);
  if (s == "[]") return Json(Json::Array{});
  if (s == "{}") return Json(Json::Object{});
  if (s.front() == '\'' || s.front() == '"') return Json(unquote(s));
  if (s.front() == '[' && s.back() == ']') {
    Json::Array arr;
    std::string_view inner = stringutil::trim_space(s.substr(1, s.size() - 2));
    if (!inner.empty()) {
      std::size_t start = 0;
      bool inQuote = false;
      char quote = '\0';
      for (std::size_t i = 0; i <= inner.size(); ++i) {
        if (i < inner.size()) {
          const char c = inner[i];
          if (inQuote) {
            if (c == quote) inQuote = false;
          } else if (c == '\'' || c == '"') {
            inQuote = true;
            quote = c;
          }
        }
        if (i == inner.size() || (inner[i] == ',' && !inQuote)) {
          auto item = stringutil::trim_space(inner.substr(start, i - start));
          if (!item.empty()) arr.push_back(parse_scalar(item));
          start = i + 1;
        }
      }
    }
    return Json(std::move(arr));
  }
  bool digits = !s.empty();
  for (const char c : s) {
    if (!std::isdigit(static_cast<unsigned char>(c)) && c != '-' && c != '+') {
      digits = false;
      break;
    }
  }
  if (digits) {
    std::int64_t value = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec == std::errc{} && ptr == s.data() + s.size()) return Json(value);
  }
  return Json(std::string(s));
}

struct YamlLine {
  int indent = 0;
  int line = 0;
  std::string text;
};

std::vector<YamlLine> preprocess(std::string_view text) {
  std::vector<YamlLine> lines;
  std::size_t pos = 0;
  int line_no = 0;
  while (pos <= text.size()) {
    ++line_no;
    const auto nl = text.find('\n', pos);
    std::string_view line =
        nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    int indent = 0;
    while (indent < static_cast<int>(line.size()) && line[static_cast<std::size_t>(indent)] == ' ')
      ++indent;
    std::string_view content = line.substr(static_cast<std::size_t>(indent));
    bool inSingle = false;
    bool inDouble = false;
    for (std::size_t i = 0; i < content.size(); ++i) {
      const char c = content[i];
      if (c == '\'' && !inDouble)
        inSingle = !inSingle;
      else if (c == '"' && !inSingle)
        inDouble = !inDouble;
      else if (c == '#' && !inSingle && !inDouble &&
               (i == 0 || std::isspace(static_cast<unsigned char>(content[i - 1])))) {
        content = content.substr(0, i);
        break;
      }
    }
    content = stringutil::trim_space(content);
    if (!content.empty() && content != "---" && content != "...") {
      lines.push_back(YamlLine{indent, line_no, std::string(content)});
    }
    if (nl == std::string_view::npos) break;
    pos = nl + 1;
  }
  return lines;
}

class YamlParser {
 public:
  explicit YamlParser(std::vector<YamlLine> lines) : lines_(std::move(lines)) {}

  Json parse() {
    if (lines_.empty()) return Json(Json::Object{});
    return parse_block(lines_[0].indent);
  }

 private:
  std::vector<YamlLine> lines_;
  std::size_t pos_ = 0;

  static bool is_seq_item(std::string_view s) {
    return s == "-" || (s.size() >= 2 && s[0] == '-' && s[1] == ' ');
  }

  static std::size_t find_colon(std::string_view s) {
    bool inSingle = false;
    bool inDouble = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
      const char c = s[i];
      if (c == '\'' && !inDouble)
        inSingle = !inSingle;
      else if (c == '"' && !inSingle)
        inDouble = !inDouble;
      else if (c == ':' && !inSingle && !inDouble &&
               (i + 1 == s.size() || std::isspace(static_cast<unsigned char>(s[i + 1])))) {
        return i;
      }
    }
    return std::string_view::npos;
  }

  Json parse_block(int indent) {
    if (pos_ >= lines_.size() || lines_[pos_].indent < indent) return Json(nullptr);
    if (is_seq_item(lines_[pos_].text)) return parse_array(indent);
    return parse_object(indent);
  }

  Json parse_object(int indent) {
    Json::Object obj;
    std::map<std::string, int> seen;
    while (pos_ < lines_.size() && lines_[pos_].indent == indent &&
           !is_seq_item(lines_[pos_].text)) {
      const std::string& line = lines_[pos_].text;
      const int line_no = lines_[pos_].line;
      const auto colon = find_colon(line);
      if (colon == std::string::npos) {
        ++pos_;
        continue;
      }
      std::string key{stringutil::trim_space(std::string_view(line).substr(0, colon))};
      if (auto it = seen.find(key); it != seen.end()) {
        throw std::runtime_error(std::format(
            "line {}: mapping key \"{}\" already defined at line {}", line_no, key, it->second));
      }
      seen[key] = line_no;
      std::string_view value = stringutil::trim_space(std::string_view(line).substr(colon + 1));
      ++pos_;
      if (value.empty()) {
        if (pos_ < lines_.size() && lines_[pos_].indent > indent) {
          obj[key] = parse_block(lines_[pos_].indent);
        } else {
          obj[key] = Json(nullptr);
        }
      } else {
        obj[key] = parse_scalar(value);
      }
    }
    return Json(std::move(obj));
  }

  Json parse_array(int indent) {
    Json::Array arr;
    while (pos_ < lines_.size() && lines_[pos_].indent == indent &&
           is_seq_item(lines_[pos_].text)) {
      std::string_view rest = stringutil::trim_space(std::string_view(lines_[pos_].text).substr(1));
      ++pos_;
      if (rest.empty()) {
        if (pos_ < lines_.size() && lines_[pos_].indent > indent) {
          arr.push_back(parse_block(lines_[pos_].indent));
        } else {
          arr.push_back(Json(nullptr));
        }
      } else {
        const auto colon = find_colon(rest);
        if (colon != std::string_view::npos) {
          Json::Object obj;
          std::string key{stringutil::trim_space(rest.substr(0, colon))};
          std::string_view val = stringutil::trim_space(rest.substr(colon + 1));
          if (val.empty() && pos_ < lines_.size() && lines_[pos_].indent > indent) {
            obj[key] = parse_block(lines_[pos_].indent);
          } else {
            obj[key] = parse_scalar(val);
          }
          while (pos_ < lines_.size() && lines_[pos_].indent > indent &&
                 !is_seq_item(lines_[pos_].text) &&
                 find_colon(lines_[pos_].text) != std::string::npos) {
            const int childIndent = lines_[pos_].indent;
            Json extra = parse_object(childIndent);
            if (extra.is_object()) {
              for (auto& [k, v] : extra.as_object()) obj[k] = std::move(v);
            }
          }
          arr.push_back(Json(std::move(obj)));
        } else {
          arr.push_back(parse_scalar(rest));
        }
      }
    }
    return Json(std::move(arr));
  }
};

template <typename T>
Result<T> field_or(const Json& obj, std::string_view key, T def) {
  const Json* v = obj.find(key);
  if (!v || v->is_null()) return def;
  return json_to<T>(*v);
}

Result<std::vector<std::string>> string_array(const Json& obj, std::string_view key) {
  const Json* v = obj.find(key);
  if (!v || v->is_null()) return std::vector<std::string>{};
  return json_to<std::vector<std::string>>(*v);
}

Result<std::chrono::nanoseconds> duration_field(const Json& obj, std::string_view key,
                                                std::chrono::nanoseconds def) {
  const Json* v = obj.find(key);
  if (!v || v->is_null()) return def;
  if (v->is_string()) {
    try {
      return parse_duration(v->as_string());
    } catch (const std::exception& e) {
      return std::unexpected(std::format("{}: {}", key, e.what()));
    }
  }
  if (v->is_number()) return json_to<std::chrono::nanoseconds>(*v);
  return std::unexpected(std::format("{}: expected duration", key));
}

std::string quote_yaml(std::string_view s) {
  std::string out = "'";
  for (const char c : s) {
    if (c == '\'')
      out += "''";
    else
      out.push_back(c);
  }
  out.push_back('\'');
  return out;
}

void write_string_list(std::ostringstream& out, std::string_view key,
                       const std::vector<std::string>& values, int indent) {
  const std::string pad(static_cast<std::size_t>(indent), ' ');
  if (values.empty()) {
    out << pad << key << ": []\n";
    return;
  }
  out << pad << key << ":\n";
  for (const auto& v : values) {
    out << pad << "  - " << quote_yaml(v) << '\n';
  }
}

}

std::chrono::nanoseconds parse_duration(std::string_view s) {
  s = stringutil::trim_space(s);
  if (s.empty()) throw std::invalid_argument("empty duration");
  bool negative = false;
  if (s.front() == '-') {
    negative = true;
    s.remove_prefix(1);
  } else if (s.front() == '+') {
    s.remove_prefix(1);
  }
  if (s == "0") return std::chrono::nanoseconds(0);
  std::int64_t total = 0;
  bool any = false;
  while (!s.empty()) {
    std::size_t i = 0;
    while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.')) ++i;
    if (i == 0) throw std::invalid_argument("invalid duration");
    const double number = std::stod(std::string(s.substr(0, i)));
    s.remove_prefix(i);
    std::string_view unit;
    if (s.starts_with("ns"))
      unit = "ns";
    else if (s.starts_with("us"))
      unit = "us";
    else if (s.starts_with("µs"))
      unit = "us";
    else if (s.starts_with("ms"))
      unit = "ms";
    else if (s.starts_with("s"))
      unit = "s";
    else if (s.starts_with("m"))
      unit = "m";
    else if (s.starts_with("h"))
      unit = "h";
    else if (s.empty())
      unit = "ns";
    else
      throw std::invalid_argument("invalid duration unit");
    s.remove_prefix(unit.size());
    double mult = 1.0;
    if (unit == "ns")
      mult = 1.0;
    else if (unit == "us")
      mult = 1e3;
    else if (unit == "ms")
      mult = 1e6;
    else if (unit == "s")
      mult = 1e9;
    else if (unit == "m")
      mult = 60e9;
    else if (unit == "h")
      mult = 3600e9;
    total += static_cast<std::int64_t>(number * mult);
    any = true;
  }
  if (!any) throw std::invalid_argument("invalid duration");
  return std::chrono::nanoseconds(negative ? -total : total);
}

std::string format_duration(std::chrono::nanoseconds d) {
  std::int64_t ns = d.count();
  if (ns == 0) return "0s";
  bool neg = ns < 0;
  if (neg) ns = -ns;
  std::string out;
  if (neg) out.push_back('-');
  const std::int64_t h = ns / 3'600'000'000'000LL;
  ns %= 3'600'000'000'000LL;
  const std::int64_t m = ns / 60'000'000'000LL;
  ns %= 60'000'000'000LL;
  const std::int64_t s = ns / 1'000'000'000LL;
  const std::int64_t rem = ns % 1'000'000'000LL;
  if (h > 0) out += std::format("{}h", h);
  if (m > 0 || h > 0) out += std::format("{}m", m);
  if (s > 0 || rem > 0 || (h == 0 && m == 0)) {
    if (rem == 0 || (h == 0 && m == 0)) {
      out += std::format("{}s", s);
    } else {
      out += std::format("{}.{:09}s", s, rem);
    }
  }
  return out;
}

Json parse_yaml(std::string_view text) { return YamlParser(preprocess(text)).parse(); }

Result<Config> config_from_json(const Json& root) {
  if (!root.is_object()) return std::unexpected("config: expected mapping");
  Config c;
  const Json* dns = root.find("dns");
  const Json* log = root.find("log");
  if (!dns || dns->is_null()) return std::unexpected("dns: no value");
  if (!log || log->is_null()) return std::unexpected("log: no value");
  if (!dns->is_object()) return std::unexpected("dns: expected mapping");
  if (!log->is_object()) return std::unexpected("log: expected mapping");

  if (const Json* mode = dns->find("upstream_mode"); mode && !mode->is_null()) {
    if (!mode->is_string()) return std::unexpected("dns.upstream_mode: expected string");
    auto parsed = dnssvc::parse_upstream_mode(mode->as_string());
    if (!parsed)
      return std::unexpected(std::format("dns.upstream_mode: unknown mode {}", mode->as_string()));
    c.dns.upstream_mode = *parsed;
  }
  if (auto v = field_or<std::vector<AddrPort>>(*dns, "addresses", {}); v)
    c.dns.addresses = *v;
  else
    return std::unexpected(std::format("dns.addresses: {}", v.error()));
  if (auto v = string_array(*dns, "bootstrap_dns"); v)
    c.dns.bootstrap_dns = *v;
  else
    return std::unexpected(std::format("dns.bootstrap_dns: {}", v.error()));
  if (auto v = string_array(*dns, "upstream_dns"); v)
    c.dns.upstream_dns = *v;
  else
    return std::unexpected(std::format("dns.upstream_dns: {}", v.error()));
  if (auto v = field_or<std::vector<Prefix>>(*dns, "dns64_prefixes", {}); v)
    c.dns.dns64_prefixes = *v;
  else
    return std::unexpected(std::format("dns.dns64_prefixes: {}", v.error()));
  if (auto v = duration_field(*dns, "upstream_timeout", std::chrono::seconds(1)); v)
    c.dns.upstream_timeout = *v;
  else
    return std::unexpected(std::format("dns.{}", v.error()));
  if (auto v = field_or<std::int64_t>(*dns, "ratelimit", 0); v)
    c.dns.ratelimit = *v;
  else
    return std::unexpected(std::format("dns.ratelimit: {}", v.error()));
  if (auto v = field_or<std::int64_t>(*dns, "cache_size", 0); v)
    c.dns.cache_size = *v;
  else
    return std::unexpected(std::format("dns.cache_size: {}", v.error()));
  if (auto v = field_or<std::int64_t>(*dns, "queue_limit", 0); v)
    c.dns.queue_limit = *v;
  else
    return std::unexpected(std::format("dns.queue_limit: {}", v.error()));
  if (auto v = field_or<bool>(*dns, "dnssec", false); v)
    c.dns.dnssec = *v;
  else
    return std::unexpected(std::format("dns.dnssec: {}", v.error()));
  if (auto v = string_array(*dns, "dnssec_trust_anchors"); v)
    c.dns.dnssec_trust_anchors = *v;
  else
    return std::unexpected(std::format("dns.dnssec_trust_anchors: {}", v.error()));
  if (auto v = field_or<bool>(*dns, "bootstrap_prefer_ipv6", false); v)
    c.dns.bootstrap_prefer_ipv6 = *v;
  else
    return std::unexpected(std::format("dns.bootstrap_prefer_ipv6: {}", v.error()));
  if (auto v = field_or<bool>(*dns, "refuse_any", false); v)
    c.dns.refuse_any = *v;
  else
    return std::unexpected(std::format("dns.refuse_any: {}", v.error()));
  if (auto v = field_or<bool>(*dns, "use_dns64", false); v)
    c.dns.use_dns64 = *v;
  else
    return std::unexpected(std::format("dns.use_dns64: {}", v.error()));

  if (auto v = field_or<bool>(*log, "verbose", false); v)
    c.log.verbose = *v;
  else
    return std::unexpected(std::format("log.verbose: {}", v.error()));

  if (auto v = field_or<std::int64_t>(root, "schema_version", 0); v)
    c.schema_version = *v;
  else
    return std::unexpected(std::format("schema_version: {}", v.error()));
  return c;
}

Json config_to_json(const Config& c) {
  Json::Object root;
  std::string mode = dnssvc::to_string(c.dns.upstream_mode);
  std::vector<AddrPort> addrs = c.dns.addresses;
  Json::Object dns;
  dns["upstream_mode"] = Json(mode);
  dns["addresses"] = to_json(addrs);
  dns["bootstrap_dns"] = to_json(c.dns.bootstrap_dns);
  dns["upstream_dns"] = to_json(c.dns.upstream_dns);
  dns["dns64_prefixes"] = to_json(c.dns.dns64_prefixes);
  dns["upstream_timeout"] = to_json(c.dns.upstream_timeout);
  dns["ratelimit"] = Json(c.dns.ratelimit);
  dns["cache_size"] = Json(c.dns.cache_size);
  dns["queue_limit"] = Json(c.dns.queue_limit);
  dns["dnssec"] = Json(c.dns.dnssec);
  dns["dnssec_trust_anchors"] = to_json(c.dns.dnssec_trust_anchors);
  dns["bootstrap_prefer_ipv6"] = Json(c.dns.bootstrap_prefer_ipv6);
  dns["refuse_any"] = Json(c.dns.refuse_any);
  dns["use_dns64"] = Json(c.dns.use_dns64);
  root["dns"] = Json(std::move(dns));
  Json::Object log;
  log["verbose"] = Json(c.log.verbose);
  root["log"] = Json(std::move(log));
  root["schema_version"] = Json(c.schema_version);
  return Json(std::move(root));
}

Result<> Config::validate() const {
  std::vector<std::string> errs;
  if (dns.upstream_timeout <= std::chrono::nanoseconds(0)) {
    errs.push_back("dns.upstream_timeout: must be positive");
  }
  for (const auto& raw : dns.upstream_dns) {
    if (auto err = dnssvc::validate_upstream_address(raw)) {
      errs.push_back(std::format("dns.upstream_dns: \"{}\": {}", raw, *err));
    }
  }
  for (const auto& raw : dns.bootstrap_dns) {
    const bool ok = AddrPort::parse(raw).has_value() || IpAddr::parse(raw).has_value();
    if (!ok) {
      errs.push_back(
          std::format("dns.bootstrap_dns: \"{}\": expected an IP address or IP:port", raw));
    }
  }
  if (dns.queue_limit < 0) {
    errs.push_back("dns.queue_limit: must not be negative");
  }
  for (const auto& line : dns.dnssec_trust_anchors) {
    auto anchor = dnssec::parse_trust_anchor(line);
    if (!anchor) {
      errs.push_back(std::format("dns.dnssec_trust_anchors: {}", anchor.error()));
    } else if (!anchor->ds && !anchor->dnskey) {
      errs.push_back("dns.dnssec_trust_anchors: empty entry");
    }
  }
  if (!errs.empty()) {
    std::string joined;
    for (const auto& e : errs) {
      if (!joined.empty()) joined += '\n';
      joined += e;
    }
    return std::unexpected(joined);
  }
  return {};
}

std::string dump_yaml(const Config& c) {
  std::ostringstream out;
  out << "dns:\n";
  out << "  upstream_mode: " << dnssvc::to_string(c.dns.upstream_mode) << '\n';
  std::vector<std::string> addrs;
  for (const auto& a : c.dns.addresses) addrs.push_back(a.to_string());
  write_string_list(out, "addresses", addrs, 2);
  write_string_list(out, "bootstrap_dns", c.dns.bootstrap_dns, 2);
  write_string_list(out, "upstream_dns", c.dns.upstream_dns, 2);
  std::vector<std::string> prefixes;
  for (const auto& p : c.dns.dns64_prefixes) prefixes.push_back(p.to_string());
  write_string_list(out, "dns64_prefixes", prefixes, 2);
  out << "  upstream_timeout: " << format_duration(c.dns.upstream_timeout) << '\n';
  out << "  ratelimit: " << c.dns.ratelimit << '\n';
  out << "  cache_size: " << c.dns.cache_size << '\n';
  out << "  queue_limit: " << c.dns.queue_limit << '\n';
  out << "  dnssec: " << (c.dns.dnssec ? "true" : "false") << '\n';
  write_string_list(out, "dnssec_trust_anchors", c.dns.dnssec_trust_anchors, 2);
  out << "  bootstrap_prefer_ipv6: " << (c.dns.bootstrap_prefer_ipv6 ? "true" : "false") << '\n';
  out << "  refuse_any: " << (c.dns.refuse_any ? "true" : "false") << '\n';
  out << "  use_dns64: " << (c.dns.use_dns64 ? "true" : "false") << '\n';
  out << "log:\n";
  out << "  verbose: " << (c.log.verbose ? "true" : "false") << '\n';
  out << "schema_version: " << c.schema_version << '\n';
  return out.str();
}

Result<Config> read_config_file(const std::string& path) {
  std::ifstream in(path);
  if (!in)
    return std::unexpected(std::format("reading config: open {}: {}", path, std::strerror(errno)));
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string text = ss.str();
  Json root;
  try {
    root = parse_yaml(text);
  } catch (const std::exception& e) {
    return std::unexpected(std::format("reading config: {}", e.what()));
  }
  auto conf = config_from_json(root);
  if (!conf) return std::unexpected(std::format("reading config: {}", conf.error()));
  return conf;
}

Result<> write_config_file(const std::string& path, const Config& c) {
  auto pending = renameio::PendingFile::create(path, 0600);
  if (!pending) return std::unexpected(std::format("writing: {}", pending.error()));
  const auto res = renameio::with_deferred_cleanup(pending->write(dump_yaml(c)), *pending);
  if (!res) return std::unexpected(std::format("writing: {}", res.error()));
  return {};
}

}
