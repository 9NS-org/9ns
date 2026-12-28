#include "core/version.hpp"

#include <format>
#include <sstream>

#ifndef NINE_VERSION
#define NINE_VERSION "v0.0.0"
#endif
#ifndef NINE_CHANNEL
#define NINE_CHANNEL "development"
#endif

namespace nine::version {

std::string channel() { return NINE_CHANNEL; }
std::string version_string() { return NINE_VERSION; }

std::string full() { return std::format("9ns, version {}", version_string()); }

std::string verbose(std::uint32_t schema_version) {
  std::ostringstream b;
  b << "9ns\n"
    << "Version: " << version_string() << '\n'
    << "Schema version: " << schema_version << '\n'
    << "Channel: " << channel() << '\n'
    << "Compiler: " << __VERSION__ << '\n'
    << "C++ standard: " << __cplusplus << '\n'
    << "OS: linux\n";
#if defined(__x86_64__)
  b << "ARCH: amd64\n";
#elif defined(__aarch64__)
  b << "ARCH: arm64\n";
#elif defined(__i386__)
  b << "ARCH: 386\n";
#else
  b << "ARCH: unknown\n";
#endif
  b << "Race: false\n";
  return b.str();
}

}
