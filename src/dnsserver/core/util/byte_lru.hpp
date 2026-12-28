#pragma once

#include <cstddef>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>

namespace nine::detail {


template <class Value>
class ByteLru {
  struct Node {
    std::string key;
    Value value;
    std::size_t charge;
  };
  using Items = std::list<Node>;
  Items items_;
  std::unordered_map<std::string, typename Items::iterator> index_;
  std::size_t bytes_ = 0;

 public:
  ByteLru() = default;
  ByteLru(const ByteLru&) = delete;
  ByteLru& operator=(const ByteLru&) = delete;

  [[nodiscard]] const Value* get(const std::string& key) {
    const auto it = index_.find(key);
    if (it == index_.end()) return nullptr;
    items_.splice(items_.begin(), items_, it->second);
    return &it->second->value;
  }

  void erase(const std::string& key) {
    const auto it = index_.find(key);
    if (it == index_.end()) return;
    bytes_ -= it->second->charge;
    items_.erase(it->second);
    index_.erase(it);
  }

  void put(const std::string& key, Value value, std::size_t charge, std::size_t budget) {
    if (budget == 0 || charge > budget) return;
    erase(key);
    while (bytes_ > budget - charge) erase(items_.back().key);
    items_.push_front(Node{key, std::move(value), charge});
    try {
      index_.emplace(items_.front().key, items_.begin());
    } catch (...) {
      items_.pop_front();
      throw;
    }
    bytes_ += charge;
  }

  void clear() {
    index_.clear();
    items_.clear();
    bytes_ = 0;
  }

  [[nodiscard]] std::size_t size() const { return index_.size(); }
  [[nodiscard]] std::size_t bytes() const { return bytes_; }
};

}
