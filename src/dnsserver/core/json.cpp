#include "core/json.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <sstream>

namespace nine {

std::int64_t Json::as_int() const {
  if (const auto* p = std::get_if<std::int64_t>(&value_)) {
    return *p;
  }
  if (const auto* d = std::get_if<double>(&value_)) {
    return static_cast<std::int64_t>(*d);
  }
  throw JsonError("json value is not a number");
}

double Json::as_double() const {
  if (const auto* d = std::get_if<double>(&value_)) {
    return *d;
  }
  if (const auto* p = std::get_if<std::int64_t>(&value_)) {
    return static_cast<double>(*p);
  }
  throw JsonError("json value is not a number");
}

const Json* Json::find(std::string_view key) const {
  if (!is_object()) {
    return nullptr;
  }
  const auto& obj = as_object();
  auto it = obj.find(key);
  return it == obj.end() ? nullptr : &it->second;
}

Json& Json::operator[](const std::string& key) {
  if (!is_object()) {
    value_ = Object{};
  }
  return std::get<Object>(value_)[key];
}

const Json& Json::at(std::string_view key) const {
  const auto* v = find(key);
  if (!v) {
    throw JsonError(std::format("missing json property: {}", key));
  }
  return *v;
}

namespace {

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Json parse() {
    skip_ws();
    Json v = parse_value();
    skip_ws();
    if (pos_ != text_.size()) {
      throw JsonError("trailing characters in json");
    }
    return v;
  }

 private:
  std::string_view text_;
  std::size_t pos_ = 0;
  int depth_ = 0;
  std::size_t values_ = 0;

  void skip_ws() {
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++pos_;
      } else {
        break;
      }
    }
  }

  char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

  char take() {
    if (pos_ >= text_.size()) {
      throw JsonError("unexpected end of json");
    }
    return text_[pos_++];
  }

  void expect(std::string_view lit) {
    if (text_.substr(pos_, lit.size()) != lit) {
      throw JsonError(std::format("expected '{}' in json", lit));
    }
    pos_ += lit.size();
  }

  Json parse_value() {
    if (++values_ > kMaxDocumentValues) throw JsonError("too many values in json");
    skip_ws();
    const char c = peek();
    if (c == '{' || c == '[') {
      if (++depth_ > kMaxDocumentDepth) throw JsonError("json is nested too deeply");
      Json v = c == '{' ? parse_object() : parse_array();
      --depth_;
      return v;
    }
    if (c == '"') return Json(parse_string());
    if (c == 't') {
      expect("true");
      return Json(true);
    }
    if (c == 'f') {
      expect("false");
      return Json(false);
    }
    if (c == 'n') {
      expect("null");
      return Json(nullptr);
    }
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
    throw JsonError(std::format("unexpected character '{}' in json", c));
  }

  Json parse_object() {
    take();
    Json::Object obj;
    skip_ws();
    if (peek() == '}') {
      take();
      return Json(std::move(obj));
    }
    while (true) {
      skip_ws();
      if (peek() != '"') {
        throw JsonError("expected string key in json object");
      }
      std::string key = parse_string();
      skip_ws();
      if (take() != ':') {
        throw JsonError("expected ':' in json object");
      }
      obj[std::move(key)] = parse_value();
      skip_ws();
      const char c = take();
      if (c == '}') break;
      if (c != ',') {
        throw JsonError("expected ',' or '}' in json object");
      }
    }
    return Json(std::move(obj));
  }

  Json parse_array() {
    take();
    Json::Array arr;
    skip_ws();
    if (peek() == ']') {
      take();
      return Json(std::move(arr));
    }
    while (true) {
      arr.push_back(parse_value());
      skip_ws();
      const char c = take();
      if (c == ']') break;
      if (c != ',') {
        throw JsonError("expected ',' or ']' in json array");
      }
    }
    return Json(std::move(arr));
  }

  static void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }

  std::uint32_t parse_hex4() {
    if (pos_ + 4 > text_.size()) {
      throw JsonError("short unicode escape in json");
    }
    unsigned value = 0;
    auto [ptr, ec] = std::from_chars(text_.data() + pos_, text_.data() + pos_ + 4, value, 16);
    if (ec != std::errc{} || ptr != text_.data() + pos_ + 4) {
      throw JsonError("bad unicode escape in json");
    }
    pos_ += 4;
    return value;
  }

  std::string parse_string() {
    if (take() != '"') {
      throw JsonError("expected '\"' in json");
    }
    std::string out;
    while (pos_ < text_.size()) {
      const char c = take();
      if (c == '"') {
        return out;
      }
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      const char esc = take();
      switch (esc) {
        case '"':
          out.push_back('"');
          break;
        case '\\':
          out.push_back('\\');
          break;
        case '/':
          out.push_back('/');
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u': {
          std::uint32_t cp = parse_hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= text_.size() && text_[pos_] == '\\' &&
              text_[pos_ + 1] == 'u') {
            pos_ += 2;
            const std::uint32_t low = parse_hex4();
            if (low < 0xDC00 || low > 0xDFFF) {
              throw JsonError("bad low surrogate in json");
            }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
          }
          append_utf8(out, cp);
          break;
        }
        default:
          throw JsonError("bad escape in json");
      }
    }
    throw JsonError("unterminated json string");
  }

  Json parse_number() {
    const std::size_t start = pos_;
    bool is_float = false;
    if (peek() == '-') ++pos_;
    if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
      throw JsonError("invalid number in json");
    }
    while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
    if (pos_ < text_.size() && text_[pos_] == '.') {
      is_float = true;
      ++pos_;
      while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
    }
    if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
      is_float = true;
      ++pos_;
      if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
      while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
    }
    const auto token = text_.substr(start, pos_ - start);
    if (!is_float) {
      std::int64_t value = 0;
      auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
      if (ec == std::errc{} && ptr == token.data() + token.size()) {
        return Json(value);
      }
    }
    std::string copy{token};
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size()) {
      throw JsonError("invalid floating point number in json");
    }
    return Json(value);
  }
};

void dump_string(std::string& out, std::string_view s) {
  out.push_back('"');
  for (const unsigned char c : s) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          out += std::format("\\u{:04x}", static_cast<unsigned>(c));
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}

void dump_value(std::string& out, const Json& v, int indent, int depth) {
  auto newline = [&](int d) {
    if (indent > 0) {
      out.push_back('\n');
      out.append(static_cast<std::size_t>(indent * d), ' ');
    }
  };
  if (v.is_null()) {
    out += "null";
  } else if (v.is_bool()) {
    out += v.as_bool() ? "true" : "false";
  } else if (v.is_int()) {
    out += std::format("{}", v.as_int());
  } else if (v.is_number()) {
    out += std::format("{}", v.as_double());
  } else if (v.is_string()) {
    dump_string(out, v.as_string());
  } else if (v.is_array()) {
    const auto& arr = v.as_array();
    out.push_back('[');
    for (std::size_t i = 0; i < arr.size(); ++i) {
      if (i != 0) out.push_back(',');
      newline(depth + 1);
      dump_value(out, arr[i], indent, depth + 1);
    }
    if (!arr.empty()) newline(depth);
    out.push_back(']');
  } else {
    const auto& obj = v.as_object();
    out.push_back('{');
    bool first = true;
    for (const auto& [key, val] : obj) {
      if (!first) out.push_back(',');
      first = false;
      newline(depth + 1);
      dump_string(out, key);
      out.push_back(':');
      if (indent > 0) out.push_back(' ');
      dump_value(out, val, indent, depth + 1);
    }
    if (!obj.empty()) newline(depth);
    out.push_back('}');
  }
}

}

Json Json::parse(std::string_view text) { return Parser(text).parse(); }

std::string Json::dump() const {
  std::string out;
  dump_value(out, *this, 0, 0);
  return out;
}

std::string Json::dump(int indent) const {
  std::string out;
  dump_value(out, *this, indent, 0);
  return out;
}

}
