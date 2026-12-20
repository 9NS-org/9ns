#include "core/platform/NetworkDns.h"
#include <chrono>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#endif
#include "core/net/Net.h"
#include "core/shared/Text.h"
#include "transports/PlainUpstream.h"
#include "core/net/Upstream.h"

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kCaptiveSession = std::chrono::minutes(5);
constexpr auto kCaptiveProbeInterval = std::chrono::seconds(30);
constexpr auto kProbeTimeout = std::chrono::seconds(3);

bool isLoopbackText(const std::string& host) {
    return host == "127.0.0.1" || host == "::1" || host.rfind("127.", 0) == 0 ||
           host.rfind("::ffff:127.", 0) == 0;
}

#ifdef _WIN32

bool isLoopbackAddress(const SOCKET_ADDRESS& address) {
    if (!address.lpSockaddr) return true;
    char text[NI_MAXHOST] = {};
    if (getnameinfo(address.lpSockaddr, static_cast<socklen_t>(address.iSockaddrLength), text,
                    sizeof(text), nullptr, 0, NI_NUMERICHOST) != 0) {
        return true;
    }
    return isLoopbackText(text);
}

    
std::vector<std::string> collectAdapterDns(std::string& suffix) {
    std::vector<std::string> servers;
    ULONG size = 16 * 1024;
    std::vector<uint8_t> buffer;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && rc == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer.assign(size, 0);
        rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST,
                                  nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),
                                  &size);
    }
    if (rc != NO_ERROR) return servers;

    for (const IP_ADAPTER_ADDRESSES* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buffer.data());
         a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (a->DnsSuffix && a->DnsSuffix[0] && suffix.empty()) {
            suffix = narrow(a->DnsSuffix);
        }
        for (const IP_ADAPTER_DNS_SERVER_ADDRESS* dns = a->FirstDnsServerAddress; dns; dns = dns->Next) {
            if (!dns->Address.lpSockaddr || isLoopbackAddress(dns->Address)) continue;
            char text[NI_MAXHOST] = {};
            if (getnameinfo(dns->Address.lpSockaddr,
                            static_cast<socklen_t>(dns->Address.iSockaddrLength), text,
                            sizeof(text), nullptr, 0, NI_NUMERICHOST) != 0) {
                continue;
            }
            const std::string host(text);
            if (host.empty()) continue;
            bool seen = false;
            for (const auto& existing : servers) {
                if (existing == host) {
                    seen = true;
                    break;
                }
            }
            if (!seen) servers.push_back(host);
        }
    }
    return servers;
}

bool detectCaptivePortal() {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_ADDRCONFIG;
    addrinfo* result = nullptr;
    if (getaddrinfo("www.msftconnecttest.com", "80", &hints, &result) != 0 || result == nullptr) {
        return false; 
    }

    bool captive = false;
    Socket sock(::socket(result->ai_family, SOCK_STREAM, IPPROTO_TCP));
    if (sock.valid()) {
        setReceiveDeadline(sock.get(), Clock::now() + kProbeTimeout);
        if (::connect(sock.get(), result->ai_addr, static_cast<int>(result->ai_addrlen)) == 0) {
            static const char kRequest[] =
                "GET /connecttest.txt HTTP/1.1\r\n"
                "Host: www.msftconnecttest.com\r\n"
                "Connection: close\r\n"
                "User-Agent: 9NS\r\n\r\n";
            if (sendAll(sock.get(), reinterpret_cast<const uint8_t*>(kRequest),
                        sizeof(kRequest) - 1)) {
                char buffer[1024] = {};
                const int n = ::recv(sock.get(), buffer, sizeof(buffer) - 1, 0);
                if (n > 0) {
                    const std::string reply(buffer, static_cast<size_t>(n));
                    const bool okBody = reply.find("Microsoft Connect Test") != std::string::npos;
                    const bool redirect =
                        reply.find("HTTP/1.1 30") != std::string::npos ||
                        reply.find("HTTP/1.0 30") != std::string::npos ||
                        reply.find("Location:") != std::string::npos;
                    captive = redirect || !okBody;
                }
            }
        }
    }
    freeaddrinfo(result);
    return captive;
}

#else

std::vector<std::string> collectAdapterDns(std::string&) { return {}; }
bool detectCaptivePortal() { return false; }

#endif

class AdapterDnsUpstream final : public Upstream {
public:
    explicit AdapterDnsUpstream(const std::vector<std::string>& servers)
        : Upstream("Adapter DNS", "plain") {
        members_.reserve(servers.size());
        for (const std::string& server : servers) {
            try {
                members_.push_back(std::make_unique<PlainUpstream>("adapter-dns", server));
            } catch (const std::exception&) {
            }
        }
    }

    bool exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) override {
        if (members_.empty()) {
            error = "No eligible adapter DNS route";
            return false;
        }
        for (const auto& member : members_) {
            if (member->exchange(query, response, error)) return true;
        }
        return false;
    }

private:
    std::vector<std::unique_ptr<PlainUpstream>> members_;
};

}  // namespace

NetworkDnsMonitor::NetworkDnsMonitor(const Config& config, Logger& logger)
    : logger_(logger), enabled_(config.captivePortalAndLocalBypass) {
    if (!enabled_) return;
    refresh();
    nextProbe_ = Clock::now();
}

NetworkDnsMonitor::~NetworkDnsMonitor() = default;

bool NetworkDnsMonitor::available() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return adapter_ != nullptr && !state_.servers.empty();
}

void NetworkDnsMonitor::refresh() {
    std::string suffix;
    std::vector<std::string> servers = collectAdapterDns(suffix);

    std::lock_guard<std::mutex> lock(mutex_);
    if (!suffix.empty()) suffix_ = suffix;
    state_.policy.enabled = true;
    state_.policy.suffix = suffix_;

    if (servers.empty()) {
        if (!state_.servers.empty()) {
            logger_.log(Logger::Level::Error,
                        "Adapter DNS unavailable; local and portal bypass cannot reach the network DNS");
        }
        state_.servers.clear();
        adapter_.reset();
        return;
    }

    if (!adapter_ || state_.servers != servers) {
        state_.servers = servers;
        adapter_ = std::make_shared<AdapterDnsUpstream>(servers);
    }
}

bool NetworkDnsMonitor::probeCaptivePortal() {
    const bool captive = detectCaptivePortal();
    std::lock_guard<std::mutex> lock(mutex_);
    state_.policy.captive = captive;
    if (captive) {
        logger_.log(Logger::Level::Info,
                    "Captive portal detected; local and portal DNS go to the adapter DNS");
        nextProbe_ = Clock::now() + kCaptiveSession;
    } else {
        nextProbe_ = Clock::now() + kCaptiveProbeInterval;
    }
    probed_ = true;
    return captive;
}

NetworkDnsSnapshot NetworkDnsMonitor::snapshot() {
    if (!enabled_) return {};

    const bool due = !probed_ || Clock::now() >= nextProbe_;
    if (due) {
        probeCaptivePortal();
        refresh();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    NetworkDnsSnapshot out;
    out.policy = state_.policy;
    out.policy.enabled = true;
    out.adapter = adapter_;
    return out;
}

NetworkDnsSource makeNetworkDnsSource(const Config& config, Logger& logger,
                                      std::unique_ptr<NetworkDnsMonitor>& owned) {
    if (!config.captivePortalAndLocalBypass) {
        owned.reset();
        return {};
    }
    owned = std::make_unique<NetworkDnsMonitor>(config, logger);
    NetworkDnsMonitor* monitor = owned.get();
    return [monitor] { return monitor->snapshot(); };
}
