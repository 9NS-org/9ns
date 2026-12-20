// Linux profile 
#ifndef _WIN32
#pragma once

#include "core/config/Config.h"
#include "core/net/Net.h"
#include <stdexcept>


inline void checkLinuxProfile(const Config& config, bool managed) {
    validateConfig(config);
    if (config.interceptInjectedDns || config.blockSystemDnsTcp || config.captivePortalAndLocalBypass) {
        throw std::runtime_error("this DNS policy option is not supported on Linux");
    }
    if (!managed && config.systemDns) {
        throw std::runtime_error("system DNS must be enabled from the packaged service profile");
    }
    if (!config.systemDns) return;
    if (config.listenPort != 53) {
        throw std::runtime_error("system DNS needs listen_port 53");
    }
    for (const auto& upstream : config.upstreams) {
        for (const auto& ip : upstream.bootstrapIps) {
            sockaddr_storage address{};
            int length = 0;
            parseEndpoint(ip, 53, address, length);
        }
        if (upstream.bootstrapIps.empty() && upstream.type != "dnscrypt" && upstream.type != "plain" &&
            upstream.address.rfind("https://", 0) != 0 && upstream.address.rfind("tls://", 0) != 0) {
            throw std::runtime_error("managed upstream '" + upstream.name + "' needs a numeric bootstrap IP");
        }
    }
}

#endif
