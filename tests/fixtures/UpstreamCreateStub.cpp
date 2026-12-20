// Test-local definition of Upstream
#include <memory>
#include <utility>

#include "core/net/Upstream.h"

std::unique_ptr<Upstream> Upstream::create(const UpstreamConfig&, const UpstreamProxyConfig&) {
    return nullptr;
}
