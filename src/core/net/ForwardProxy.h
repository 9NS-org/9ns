#pragma once
#include <cstdint>
#include <memory>
#include "core/config/Config.h"
class Logger;
class Resolver;
class ForwardProxy {
public:
    ForwardProxy(Resolver& resolver, Logger& logger, const ForwardProxyConfig& config);
    ~ForwardProxy();
    ForwardProxy(const ForwardProxy&) = delete;
    ForwardProxy& operator=(const ForwardProxy&) = delete;

    void start();
    void stop();
    bool running() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};
