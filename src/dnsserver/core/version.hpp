#pragma once

#include <cstdint>
#include <string>

namespace nine::version {

inline constexpr const char* kChannelBeta = "beta";
inline constexpr const char* kChannelCandidate = "candidate";
inline constexpr const char* kChannelDevelopment = "development";
inline constexpr const char* kChannelEdge = "edge";
inline constexpr const char* kChannelRelease = "release";

std::string channel();
std::string version_string();
std::string full();
std::string verbose(std::uint32_t schema_version);

}
