#include "core/Engine.h"

#ifdef _WIN32
#include <ws2tcpip.h>
#include "core/Text.h"
#else
#include "core/SocketPlatform.h"
#endif

#include <stdexcept>
#include <utility>

namespace {

// Without a bootstrap IP, resolving the DoH host via system DNS can loop back to this proxy.
void warnAboutHostNames(const Config& config, Logger& logger) {
    for (const auto& up : config.upstreams) {
        if (up.type != "doh" || up.address.size() <= 8 || !up.bootstrapIps.empty()) {
            continue;
        }
        const std::string rest = up.address.substr(8);  // validated to start with "https://"
        if (!rest.empty() && rest[0] == '[') {
            continue;  // a bracketed host is an IPv6 literal, which needs no name lookup
        }
        const std::string host = rest.substr(0, rest.find_first_of("/:?"));
        in_addr addr{};
        if (inet_pton(AF_INET, host.c_str(), &addr) != 1) {
            logger.log(Logger::Level::Error,
                       "DoH upstream '" + up.name + "' uses a host name. With system DNS on, resolving it "
                       "goes through this proxy and can fail. Use an IP address in the URL.");
        }
    }
}

}  // namespace

Engine::Engine(Logger& logger, const std::string& backupPath)
    : logger_(logger),
#ifdef _WIN32
      systemDns_(widen(backupPath), logger)
#else
      systemDns_(std::filesystem::path(backupPath), logger)
#endif
{
}

Engine::~Engine() {
    stop();
}

void Engine::recoverSystemDns() {
    systemDns_.restoreLeftover();
}

void Engine::start(const Config& config, Resolver::EventSink sink) {
    stop();
    config_ = config;

    NetworkDnsSource netSource = makeNetworkDnsSource(config, logger_, networkDns_);
    auto resolver = std::make_unique<Resolver>(config, logger_, std::move(netSource));
    resolver->setEventSink(std::move(sink));
    auto proxy = std::make_unique<Proxy>(*resolver, logger_, config.listenPort);
    proxy->start();
    resolver_ = std::move(resolver);
    proxy_ = std::move(proxy);
    port_ = config.listenPort;
    std::string policyError;
    if (!dnsPolicyGuard_.apply(config.interceptInjectedDns, config.blockSystemDnsTcp, policyError)) {
        logger_.log(Logger::Level::Error, "DNS policy filters not applied: " + policyError);
    } else if (config.interceptInjectedDns || config.blockSystemDnsTcp) {
        logger_.log(Logger::Level::Info,
                    std::string("DNS policy active (") +
                        (config.interceptInjectedDns ? "intercept injected UDP/53" : "") +
                        (config.interceptInjectedDns && config.blockSystemDnsTcp ? ", " : "") +
                        (config.blockSystemDnsTcp ? "block system DNS over TCP" : "") + ")");
    }

    if (config.forwardProxy.enabled) {
        try {
            auto forward = std::make_unique<ForwardProxy>(*resolver_, logger_, config.forwardProxy);
            forward->start();
            forwardProxy_ = std::move(forward);
            logger_.log(Logger::Level::Info, "Forward proxy listening on loopback port " + std::to_string(config.forwardProxy.port));
        } catch (const std::exception& e) {
            logger_.log(Logger::Level::Error, "Forward proxy unavailable: " + std::string(e.what()));
        }
    }

    if (config.systemDns) {
        warnAboutHostNames(config, logger_);
        if (!applySystemDns()) {
            logger_.log(Logger::Level::Error,
                "System DNS could not be automatically configured on network adapters. "
                "The DNS proxy is active and listening on port 53. "
                "Ensure 9NS is run as Administrator or configure adapter DNS to 127.0.0.1 manually.");
        }
    }
}

void Engine::stop() {
    dnsPolicyGuard_.clear();
    systemDns_.restore();
    forwardProxy_.reset();
    proxy_.reset();
    resolver_.reset();
    networkDns_.reset();
}

bool Engine::applySystemDns() {
    if (!running()) {
        return false;
    }
    if (port_ != 53) {
        logger_.log(Logger::Level::Error, "System DNS needs listen_port 53");
        return false;
    }
    // Only advertise ::1 when an IPv6 loopback listener actually accepted the bind; otherwise
    // clients would be pointed at an address nothing serves.
    const bool advertiseIpv6 = config_.ipv6Loopback && proxy_ && proxy_->hasIpv6Listeners();
    return systemDns_.apply(config_.preventDnsLeaks, advertiseIpv6);
}
