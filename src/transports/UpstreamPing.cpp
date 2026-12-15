#include "transports/Upstream.h"
#include <chrono>

bool Upstream::ping(uint32_t& rttMs, std::string& error) {
    const auto probe = dns::makeQuery(0x1234, testHostname_, dns::kTypeA);
    if (probe.empty()) {
        error = "Invalid DNS test hostname";
        return false;
    }
    dns::Bytes reply;
    const auto start = std::chrono::steady_clock::now();
    if (!exchange(probe, reply, error)) {
        return false;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    rttMs = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
    return true;
}
