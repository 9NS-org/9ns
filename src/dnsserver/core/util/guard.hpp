#pragma once

#include <exception>
#include <string>
#include <string_view>
#include <utility>

#include "core/log.hpp"

namespace nine {

template <typename F>
bool run_guarded(const Logger& logger, std::string_view what, F&& f) noexcept {
  try {
    std::string error = "unknown exception";
    try {
      std::forward<F>(f)();
      return true;
    } catch (const std::exception& e) {
      error = e.what();
    } catch (...) {
    }
    logger.error(what, {{"error", error}});
  } catch (...) {
  }
  return false;
}

}
