#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nine::stringutil {

[[nodiscard]] inline char to_lower_char(char c) noexcept {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

[[nodiscard]] inline char to_upper_char(char c) noexcept {
  return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
}

[[nodiscard]] inline std::string to_lower(std::string_view s) {
  std::string out(s);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

[[nodiscard]] inline std::string to_upper(std::string_view s) {
  std::string out(s);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

[[nodiscard]] inline std::string to_lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

[[nodiscard]] inline bool equal_fold(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (to_lower_char(a[i]) != to_lower_char(b[i])) return false;
  }
  return true;
}

[[nodiscard]] inline bool has_prefix_fold(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && equal_fold(s.substr(0, prefix.size()), prefix);
}

[[nodiscard]] inline bool has_suffix_fold(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && equal_fold(s.substr(s.size() - suffix.size()), suffix);
}

[[nodiscard]] inline bool contains_fold(std::string_view haystack, std::string_view needle) {
  if (needle.empty()) return true;
  if (needle.size() > haystack.size()) return false;
  for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
    if (equal_fold(haystack.substr(i, needle.size()), needle)) return true;
  }
  return false;
}

[[nodiscard]] inline std::string_view trim_space(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}

[[nodiscard]] inline bool has_prefix(std::string_view s, std::string_view prefix) {
  return s.starts_with(prefix);
}

[[nodiscard]] inline bool has_suffix(std::string_view s, std::string_view suffix) {
  return s.ends_with(suffix);
}

[[nodiscard]] inline std::vector<std::string_view> split(std::string_view s, char delim) {
  std::vector<std::string_view> out;
  std::size_t pos = 0;
  for (;;) {
    const auto next = s.find(delim, pos);
    if (next == std::string_view::npos) {
      out.push_back(s.substr(pos));
      break;
    }
    out.push_back(s.substr(pos, next - pos));
    pos = next + 1;
  }
  return out;
}

[[nodiscard]] inline std::vector<std::string_view> split_n(std::string_view s, char delim,
                                                           std::size_t n) {
  std::vector<std::string_view> out;
  std::size_t pos = 0;
  while (out.size() + 1 < n) {
    const auto next = s.find(delim, pos);
    if (next == std::string_view::npos) break;
    out.push_back(s.substr(pos, next - pos));
    pos = next + 1;
  }
  out.push_back(s.substr(pos));
  return out;
}

[[nodiscard]] inline std::vector<std::string_view> split_ws(std::string_view s) {
  std::vector<std::string_view> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    const std::size_t start = i;
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i > start) out.push_back(s.substr(start, i - start));
  }
  return out;
}

template <typename Range>
[[nodiscard]] inline std::string join(const Range& items, std::string_view sep) {
  std::string out;
  bool first = true;
  for (const auto& item : items) {
    if (!first) out.append(sep);
    first = false;
    out.append(item);
  }
  return out;
}

[[nodiscard]] inline std::string join(const std::vector<std::string>& items, std::string_view sep) {
  return join<std::vector<std::string>>(items, sep);
}

[[nodiscard]] inline std::string replace_all(std::string s, std::string_view from,
                                             std::string_view to) {
  if (from.empty()) return s;
  for (std::size_t pos = 0; (pos = s.find(from, pos)) != std::string::npos; pos += to.size()) {
    s.replace(pos, from.size(), to);
  }
  return s;
}

[[nodiscard]] inline int natural_compare(std::string_view a, std::string_view b) {
  std::size_t i = 0;
  std::size_t j = 0;
  while (i < a.size() && j < b.size()) {
    const bool da = std::isdigit(static_cast<unsigned char>(a[i])) != 0;
    const bool db = std::isdigit(static_cast<unsigned char>(b[j])) != 0;
    if (da && db) {
      std::size_t ai = i;
      while (i < a.size() && std::isdigit(static_cast<unsigned char>(a[i]))) ++i;
      std::size_t bj = j;
      while (j < b.size() && std::isdigit(static_cast<unsigned char>(b[j]))) ++j;
      std::string_view na = a.substr(ai, i - ai);
      std::string_view nb = b.substr(bj, j - bj);
      while (na.size() > 1 && na.front() == '0') na.remove_prefix(1);
      while (nb.size() > 1 && nb.front() == '0') nb.remove_prefix(1);
      if (na.size() != nb.size()) return na.size() < nb.size() ? -1 : 1;
      if (na != nb) return na < nb ? -1 : 1;
      continue;
    }
    if (a[i] != b[j]) {
      return static_cast<unsigned char>(a[i]) < static_cast<unsigned char>(b[j]) ? -1 : 1;
    }
    ++i;
    ++j;
  }
  if (i == a.size() && j == b.size()) return 0;
  return i == a.size() ? -1 : 1;
}

struct NaturalLess {
  [[nodiscard]] bool operator()(std::string_view a, std::string_view b) const {
    return natural_compare(a, b) < 0;
  }
};

[[nodiscard]] inline std::vector<std::string> fields_lower(std::string_view s) {
  std::vector<std::string> out;
  for (auto v : split_ws(s)) out.push_back(to_lower(v));
  return out;
}

}
