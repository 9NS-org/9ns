#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include "core/config/Config.h"
#include "core/wire/DnsMessage.h"
class Upstream {
public:
    virtual ~Upstream() = default;
    static std::unique_ptr<Upstream> create(const UpstreamConfig& config,
                                            const UpstreamProxyConfig& proxy = {});
    virtual bool exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) = 0;
    virtual bool ping(uint32_t& rttMs, std::string& error);
    void setTestHostname(const std::string& host) { testHostname_ = host; }

    const std::string& name() const { return name_; }
    const std::string& type() const { return type_; }
    bool isAuthenticated() const { return authenticated_; }
    static bool isAuthenticatedChannel(const std::string& type, bool tlsVerify) {
        if (type == "dnscrypt") {
            return true;
        }
        if (type == "doh" || type == "dot" || type == "doq") {
            return tlsVerify;
        }
        return false;
    }

protected:
    Upstream(std::string name, std::string type, UpstreamProxyConfig proxy = {})
        : name_(std::move(name)), type_(std::move(type)), upstreamProxy_(std::move(proxy)) {}
    void setAuthenticated(bool authenticated) { authenticated_ = authenticated; }
    const UpstreamProxyConfig& upstreamProxy() const { return upstreamProxy_; }
private:
    void setUpstreamProxy(const UpstreamProxyConfig& proxy) {
        upstreamProxy_ = proxy;
        onUpstreamProxyChanged();
    }

    std::string name_;
    std::string type_;
    std::string testHostname_ = "example.com";
    bool authenticated_ = false;
    UpstreamProxyConfig upstreamProxy_;

protected:
    virtual void onUpstreamProxyChanged() {}
};
