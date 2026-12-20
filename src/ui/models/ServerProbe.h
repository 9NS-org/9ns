#pragma once

#include "core/net/Upstream.h"
#include "ui/models/ResolverJobs.h"

inline ResolverJobs::Probe serverProbe(const std::string& hostname) {
    return [hostname](const UpstreamConfig& config, uint32_t& rttMs, std::string& error) {
        auto upstream = Upstream::create(config);
        upstream->setTestHostname(hostname);
        return upstream->ping(rttMs, error);
    };
}
