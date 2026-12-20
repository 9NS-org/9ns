// The single selection point for upstream transports

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/config/Stamp.h"
#include "core/wire/DnsMessage.h"
#include "core/net/Upstream.h"
#include "transports/DnsCryptUpstream.h"
#include "transports/DohUpstream.h"
#include "transports/DoqUpstream.h"
#include "transports/DotUpstream.h"
#include "transports/OdohUpstream.h"
#include "transports/PlainUpstream.h"

namespace {

std::unique_ptr<Upstream> makeUpstream(const UpstreamConfig& config) {
    if (config.type == "nextdns") {
        throw std::runtime_error("upstream '" + config.name +
                                 "': the NextDNS protocol was removed from 9NS; choose and "
                                 "configure a supported replacement upstream (plain, doh, dot, "
                                 "dnscrypt, odoh or doq)");
    }
    if (!config.stamp.empty()) {
        DnsStamp stamp;
        std::string error;
        if (!parseStamp(config.stamp, stamp, error)) {
            throw std::runtime_error("upstream '" + config.name + "': " + error);
        }
        if (stamp.protocol == DnsStamp::Protocol::DoH) {
            UpstreamConfig resolved = config;
            resolved.type = "doh";
            resolved.address = stamp.url;
            resolved.stamp.clear();
            return makeUpstream(resolved);
        }
        if (stamp.protocol == DnsStamp::Protocol::Odoh) {
            UpstreamConfig resolved = config;
            resolved.type = "odoh";
            resolved.address = stamp.url;
            resolved.stamp.clear();
            return makeUpstream(resolved);
        }
        if (stamp.protocol == DnsStamp::Protocol::OdohRelay) {
            throw std::runtime_error("upstream '" + config.name +
                                     "': an ODoH relay stamp goes into the proxy field of an odoh upstream");
        }
        if (stamp.protocol == DnsStamp::Protocol::DoQ) {
            UpstreamConfig resolved = config;
            resolved.type = "doq";
            resolved.address = stamp.address;
            resolved.port = stamp.port;
            resolved.stamp.clear();
            return makeUpstream(resolved);
        }
        return std::make_unique<DnsCryptUpstream>(config.name, stamp);
    }
    if (config.type == "dot") {
        return std::make_unique<DotUpstream>(config.name, config);
    }
    if (config.type == "plain") {
        return std::make_unique<PlainUpstream>(config.name, config.address);
    }
    if (config.type == "doh") {
        return makeDohUpstream(config.name, config.address, config.bootstrapIps);
    }
    if (config.type == "odoh") {
        return std::make_unique<OdohUpstream>(config.name, config.address, config.proxy, config.bootstrapIps);
    }
    if (config.type == "doq") {
        return std::make_unique<DoqUpstream>(config);
    }
    if (config.type == "doh3") {
        throw std::runtime_error("upstream '" + config.name +
                                 "': DoH3 (HTTP/3) is not implemented in this build; use doh or doq");
    }
    throw std::runtime_error("upstream '" + config.name + "': unknown type '" + config.type + "'");
}

}  // namespace

std::unique_ptr<Upstream> Upstream::create(const UpstreamConfig& config,
                                           const UpstreamProxyConfig& proxy) {
    std::unique_ptr<Upstream> upstream = makeUpstream(config);
    upstream->setUpstreamProxy(proxy);
    upstream->setAuthenticated(isAuthenticatedChannel(upstream->type(), config.tlsVerify));
    return upstream;
}
