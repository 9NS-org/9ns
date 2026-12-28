#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/json.hpp"
#include "core/net.hpp"
#include "core/service.hpp"

namespace nine {

template <typename T>
struct Codec;

template <>
struct Codec<bool> {
  static Result<bool> from_json(const Json& j) {
    if (!j.is_bool()) return std::unexpected("expected boolean");
    return j.as_bool();
  }
  static Json to_json(bool v) { return Json(v); }
};

template <std::signed_integral T>
struct Codec<T> {
  static Result<T> from_json(const Json& j) {
    if (!j.is_number()) return std::unexpected("expected integer");
    if (j.is_int()) return static_cast<T>(j.as_int());
    const double d = j.as_double();
    if (d != static_cast<double>(static_cast<T>(d))) {
      return std::unexpected("expected integer value");
    }
    return static_cast<T>(d);
  }
  static Json to_json(T v) { return Json(static_cast<std::int64_t>(v)); }
};

template <>
struct Codec<std::string> {
  static Result<std::string> from_json(const Json& j) {
    if (!j.is_string()) return std::unexpected("expected string");
    return j.as_string();
  }
  static Json to_json(const std::string& v) { return Json(v); }
};

template <typename T>
struct Codec<std::vector<T>> {
  static Result<std::vector<T>> from_json(const Json& j) {
    if (!j.is_array()) return std::unexpected("expected array");
    std::vector<T> out;
    out.reserve(j.as_array().size());
    for (const auto& item : j.as_array()) {
      auto parsed = Codec<T>::from_json(item);
      if (!parsed) return std::unexpected(parsed.error());
      out.push_back(std::move(*parsed));
    }
    return out;
  }
  static Json to_json(const std::vector<T>& v) {
    Json::Array arr;
    arr.reserve(v.size());
    for (const auto& item : v) arr.push_back(Codec<T>::to_json(item));
    return Json(std::move(arr));
  }
};

template <>
struct Codec<IpAddr> {
  static Result<IpAddr> from_json(const Json& j) {
    if (!j.is_string()) return std::unexpected("expected IP address string");
    auto ip = IpAddr::parse(j.as_string());
    if (!ip) return std::unexpected(std::format("bad IP address: {}", j.as_string()));
    return *ip;
  }
  static Json to_json(const IpAddr& v) { return Json(v.to_string()); }
};

template <>
struct Codec<AddrPort> {
  static Result<AddrPort> from_json(const Json& j) {
    if (!j.is_string()) return std::unexpected("expected address:port string");
    auto ap = AddrPort::parse(j.as_string());
    if (!ap) return std::unexpected(std::format("bad address:port: {}", j.as_string()));
    return *ap;
  }
  static Json to_json(const AddrPort& v) { return Json(v.to_string()); }
};

template <>
struct Codec<Prefix> {
  static Result<Prefix> from_json(const Json& j) {
    if (!j.is_string()) return std::unexpected("expected CIDR prefix string");
    auto p = Prefix::parse(j.as_string());
    if (!p) return std::unexpected(std::format("bad prefix: {}", j.as_string()));
    return *p;
  }
  static Json to_json(const Prefix& v) { return Json(v.to_string()); }
};

template <>
struct Codec<std::chrono::nanoseconds> {
  static Result<std::chrono::nanoseconds> from_json(const Json& j) {
    if (!j.is_number()) return std::unexpected("parsing json time: expected number");
    const double ms = j.as_double();
    return std::chrono::nanoseconds(static_cast<std::int64_t>(ms * 1'000'000.0));
  }
  static Json to_json(std::chrono::nanoseconds d) {
    const double ms = static_cast<double>(d.count()) / 1'000'000.0;
    if (ms == static_cast<double>(static_cast<std::int64_t>(ms))) {
      return Json(static_cast<std::int64_t>(ms));
    }
    return Json(ms);
  }
};

template <typename T>
std::expected<T, Error> json_to(const Json& j) {
  return Codec<std::decay_t<T>>::from_json(j);
}

template <typename T>
Json to_json(const T& v) {
  return Codec<std::decay_t<T>>::to_json(v);
}

template <typename T>
struct NonRemovable {
  T value{};
  bool is_set = false;

  static std::expected<NonRemovable<T>, Error> from_json(const Json& j) {
    if (j.is_null()) {
      return std::unexpected("property cannot be removed");
    }
    auto parsed = Codec<std::decay_t<T>>::from_json(j);
    if (!parsed) return std::unexpected(parsed.error());
    return NonRemovable<T>{std::move(*parsed), true};
  }

  void set(T& target) const {
    if (is_set) target = value;
  }
};

}
