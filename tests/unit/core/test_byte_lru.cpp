#include "util/byte_lru.hpp"

#include <cstddef>
#include <iostream>
#include <limits>
#include <memory>
#include <string>

#define REQUIRE(expr) do { if (!(expr)) { std::cerr << #expr << '\n'; return 1; } } while (false)

int main() {
  nine::detail::ByteLru<std::unique_ptr<int>> c;
  const auto put = [&](const std::string& key, int value, std::size_t charge) {
    c.put(key, std::make_unique<int>(value), charge, 6);
  };
  put("a", 1, 3);
  put("b", 2, 3);
  REQUIRE(c.size() == 2 && c.bytes() == 6);
  const auto* hit = c.get("a");
  REQUIRE(hit && **hit == 1);
  put("c", 3, 3);
  REQUIRE(!c.get("b") && c.get("a") && c.get("c"));
  put("c", 4, 7);
  hit = c.get("c");
  REQUIRE(hit && **hit == 3);
  put("c", 5, 1);
  hit = c.get("c");
  REQUIRE(c.bytes() == 4 && hit && **hit == 5);
  put("d", 6, 6);
  REQUIRE(c.size() == 1 && c.bytes() == 6 && !c.get("a") && !c.get("c"));
  c.erase("d");
  c.erase("absent");
  REQUIRE(c.size() == 0 && c.bytes() == 0);
  c.put("zero", std::make_unique<int>(0), 1, 0);
  REQUIRE(!c.get("zero"));
  const auto max = std::numeric_limits<std::size_t>::max();
  c.put("large", std::make_unique<int>(1), max, max);
  c.put("small", std::make_unique<int>(2), 1, max);
  REQUIRE(!c.get("large") && c.bytes() == 1);
  c.clear();
  REQUIRE(!c.get("small") && c.bytes() == 0 && c.size() == 0);
  return 0;
}
