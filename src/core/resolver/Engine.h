#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "core/config/Config.h"
#include "core/resolver/DnsPolicyGuard.h"
#include "core/resolver/Resolver.h"
#include "core/platform/SystemDns.h"
class ForwardProxy;
class Logger;
class NetworkDnsMonitor;
class Proxy;
class Engine {
public:
    Engine(Logger& logger, const std::string& backupPath);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    void recoverSystemDns();
    void start(const Config& config, Resolver::EventSink sink = {});
    void stop();
    bool running() const { return proxy_ != nullptr; }
    uint16_t port() const { return port_; }
    bool systemDnsActive() const { return systemDns_.active(); }
    Resolver* resolver() { return resolver_.get(); }
    bool forwardProxyRunning() const;
    bool forwardProxyEnabled() const { return config_.forwardProxy.enabled; }
    uint16_t forwardProxyPort() const { return config_.forwardProxy.port; }

private:
    bool applySystemDns();
    Logger& logger_;
    SystemDns systemDns_;
    Config config_;
    std::unique_ptr<NetworkDnsMonitor> networkDns_;
    DnsPolicyGuard dnsPolicyGuard_;
    std::unique_ptr<Resolver> resolver_;
    std::unique_ptr<Proxy> proxy_;
    std::unique_ptr<ForwardProxy> forwardProxy_;
    uint16_t port_ = 0;
};
