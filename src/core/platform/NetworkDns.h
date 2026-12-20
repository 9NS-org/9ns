#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "core/config/Config.h"
#include "core/shared/Logger.h"
#include "core/resolver/Resolver.h"

class Upstream;
class NetworkDnsMonitor {
public:
    explicit NetworkDnsMonitor(const Config& config, Logger& logger);
    ~NetworkDnsMonitor();
    NetworkDnsMonitor(const NetworkDnsMonitor&) = delete;
    NetworkDnsMonitor& operator=(const NetworkDnsMonitor&) = delete;
    NetworkDnsSnapshot snapshot();
    bool available() const;

private:
    using Clock = std::chrono::steady_clock;

    struct State {
        networkdns::Policy policy;
        std::vector<std::string> servers;
    };

    void refresh();
    bool probeCaptivePortal();

    Logger& logger_;
    std::string suffix_;
    bool enabled_ = false;
    mutable std::mutex mutex_;
    State state_;
    std::shared_ptr<Upstream> adapter_;
    Clock::time_point nextProbe_{};
    bool probed_ = false;
};

NetworkDnsSource makeNetworkDnsSource(const Config& config, Logger& logger,
                                      std::unique_ptr<NetworkDnsMonitor>& owned);
