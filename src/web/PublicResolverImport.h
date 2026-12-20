#pragma once
#include <optional>
#include <string>
#include <vector>
#include "core/config/Config.h"
#include "web/PublicResolversLoader.h"

namespace resolvers {
bool resolverCandidate(const PublicDnsItem& item, UpstreamConfig& upstream, std::string& error);
bool importCandidate(const Config& original, const std::vector<PublicDnsItem>& selection,
                     const std::optional<std::string>& poolName, Config& candidate, std::string& error);

}
