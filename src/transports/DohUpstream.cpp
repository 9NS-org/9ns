// DNS over HTTPS implementation.

#include "transports/DohUpstream.h"
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#else
#include "core/net/LinuxHttp.h"
#endif
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "core/wire/DnsMessage.h"
#include "core/shared/Text.h"
#include "core/net/ProxyTunnel.h"
#include "core/net/Upstream.h"
#pragma comment(lib, "winhttp.lib")

namespace {

#ifdef _WIN32
constexpr size_t kMaxDohReply = 65535;
constexpr int kDohTimeoutMs = 3000;

#ifndef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
#define WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL 133
#define WINHTTP_PROTOCOL_FLAG_HTTP2 0x1
#endif

#ifndef WINHTTP_OPTION_RESOLUTION_HOSTNAME
#define WINHTTP_OPTION_RESOLUTION_HOSTNAME 165
#endif

// Closes a WinHTTP handle on destruction.
class WinHttpHandle {
public:
    explicit WinHttpHandle(HINTERNET handle) : handle_(handle) {}
    WinHttpHandle(WinHttpHandle&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }
    WinHttpHandle& operator=(WinHttpHandle&& other) noexcept {
        if (this != &other) {
            if (handle_) {
                WinHttpCloseHandle(handle_);
            }
            handle_ = other.handle_;
            other.handle_ = nullptr;
        }
        return *this;
    }
    ~WinHttpHandle() {
        if (handle_) {
            WinHttpCloseHandle(handle_);
        }
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;

    HINTERNET get() const { return handle_; }

private:
    HINTERNET handle_;
};

// DNS over HTTPS (RFC 8484) with POST. Supports bootstrap IPs and HTTP/2.
class DohUpstream : public Upstream {
public:
    DohUpstream(std::string name, const std::string& url, std::vector<std::string> bootstrapIps = {})
        : Upstream(std::move(name), "doh"), bootstrapIps_(std::move(bootstrapIps)) {
        parseUrl(url);
    }

    bool exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) override {
        std::wstring proxyName;
        const bool proxied = winHttpProxyName(upstreamProxy(), 8080, proxyName, error);
        if (upstreamProxy().enabled && !proxied) return false;
        const auto session = getSession(proxied, proxyName, error);
        if (!session) return false;

        WinHttpHandle conn(WinHttpConnect(session, host_.c_str(), port_, 0));
        if (!conn.get()) {
            error = "cannot connect to DoH server (error " + std::to_string(GetLastError()) + ")";
            return false;
        }

        WinHttpHandle request(WinHttpOpenRequest(conn.get(), L"POST", path_.c_str(), nullptr,
                                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                 WINHTTP_FLAG_SECURE));
        if (!request.get()) {
            error = "cannot open DoH request (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        if (proxied) applyWinHttpCredentials(request.get(), upstreamProxy());
        if (!bootstrapIps_.empty() && !proxied) {
            const std::wstring bootstrap = widen(bootstrapIps_.front());
            const bool resolutionOverridden =
                WinHttpSetOption(request.get(), WINHTTP_OPTION_RESOLUTION_HOSTNAME,
                                 const_cast<wchar_t*>(bootstrap.c_str()),
                                 static_cast<DWORD>((bootstrap.size() + 1) * sizeof(wchar_t))) != FALSE;
            if (!resolutionOverridden) {
                WinHttpHandle ipConn(WinHttpConnect(session, bootstrap.c_str(), port_, 0));
                if (!ipConn.get()) {
                    error = "cannot connect to DoH server (error " + std::to_string(GetLastError()) + ")";
                    return false;
                }
                WinHttpHandle ipRequest(WinHttpOpenRequest(ipConn.get(), L"POST", path_.c_str(), nullptr,
                                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                           WINHTTP_FLAG_SECURE));
                if (!ipRequest.get()) {
                    error = "cannot open DoH request (error " + std::to_string(GetLastError()) + ")";
                    return false;
                }
                conn = std::move(ipConn);
                request = std::move(ipRequest);
            }
        }

        DWORD disabled = WINHTTP_DISABLE_COOKIES;
        if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) {
            error = "cannot disable cookies for DoH request";
            return false;
        }

        std::wstring headers = L"Content-Type: application/dns-message\r\nAccept: application/dns-message\r\nHost: " + host_ + L"\r\n";
        const DWORD size = static_cast<DWORD>(query.size());
        if (!WinHttpSendRequest(request.get(), headers.c_str(), static_cast<DWORD>(-1L),
                                const_cast<uint8_t*>(query.data()), size, size, 0)) {
            error = "cannot send DoH request (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        if (!WinHttpReceiveResponse(request.get(), nullptr)) {
            error = "no DoH reply (error " + std::to_string(GetLastError()) + ")";
            return false;
        }

        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) ||
            status != 200) {
            error = "DoH server replied with HTTP status " + std::to_string(status);
            return false;
        }

        response.clear();
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.get(), &available)) {
                error = "cannot read DoH reply (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
            if (available == 0) {
                break;
            }
            if (response.size() + available > kMaxDohReply) {
                error = "DoH reply is too large";
                return false;
            }
            const size_t offset = response.size();
            response.resize(offset + available);
            DWORD read = 0;
            if (!WinHttpReadData(request.get(), response.data() + offset, available, &read)) {
                error = "cannot read DoH reply data (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
            response.resize(offset + read);
        }

        if (response.size() < dns::kHeaderSize) {
            error = "DoH reply is too short";
            return false;
        }
        if (!dns::isResponseFor(response, query)) {
            error = "DoH reply does not match the query";
            return false;
        }
        return true;
    }

private:
    HINTERNET getSession(bool proxied, const std::wstring& proxyName, std::string& error) {
        std::lock_guard<std::mutex> lock(sessionMutex_);
        if (session_.get()) return session_.get();
        WinHttpHandle session(WinHttpOpen(L"9NS/1.0",
                                          proxied ? WINHTTP_ACCESS_TYPE_NAMED_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
                                          proxied ? proxyName.c_str() : WINHTTP_NO_PROXY_NAME,
                                          WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session.get() || !WinHttpSetTimeouts(session.get(), kDohTimeoutMs, kDohTimeoutMs,
                                                   kDohTimeoutMs, kDohTimeoutMs)) {
            error = "cannot initialize HTTP session (error " + std::to_string(GetLastError()) + ")";
            return nullptr;
        }
        DWORD http2Flag = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(session.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2Flag, sizeof(http2Flag));
        session_ = std::move(session);
        return session_.get();
    }

    std::mutex sessionMutex_;
    WinHttpHandle session_{nullptr};

    void parseUrl(const std::string& url) {
        const std::wstring wide = widen(url);
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        parts.dwSchemeLength = static_cast<DWORD>(-1);
        parts.dwHostNameLength = static_cast<DWORD>(-1);
        parts.dwUrlPathLength = static_cast<DWORD>(-1);
        parts.dwExtraInfoLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(wide.c_str(), static_cast<DWORD>(wide.size()), 0, &parts)) {
            throw std::runtime_error("DoH address '" + url + "' is not a valid URL");
        }
        if (parts.nScheme != INTERNET_SCHEME_HTTPS) {
            throw std::runtime_error("DoH address '" + url + "' must use https");
        }
        host_.assign(parts.lpszHostName, parts.dwHostNameLength);
        port_ = parts.nPort;
        if (parts.dwUrlPathLength > 0) {
            path_.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
        }
        if (parts.dwExtraInfoLength > 0) {
            path_.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        }
        if (path_.empty()) {
            path_ = L"/";
        }
    }

    std::wstring host_;
    std::wstring path_;
    INTERNET_PORT port_ = 443;
    std::vector<std::string> bootstrapIps_;
};
#else
class DohUpstream final : public Upstream {
public:
    DohUpstream(std::string name, const std::string& url, std::vector<std::string> bootstrapIps = {})
        : Upstream(std::move(name), "doh"), endpoint_(url), bootstrapIps_(std::move(bootstrapIps)) {
        if (lh::parseUrl(endpoint_).isEmpty()) {
            throw std::runtime_error("DoH address '" + url + "' is not a valid https URL");
        }
    }

    bool exchange(const dns::Bytes& query, dns::Bytes& response, std::string& error) override {
        response.clear();
        if (query.size() < dns::kHeaderSize || query.size() > 65535) {
            error = "invalid query size for DoH";
            return false;
        }
        lh::Buffer out{{}, 65535};
        long status = 0;
        if (!lh::request(endpoint_, "application/dns-message", &query, bootstrapIps_, upstreamProxy(),
                         out, status, error)) {
            return false;
        }
        if (!dns::isResponseFor(out.bytes, query)) {
            error = "DoH reply does not match the query";
            return false;
        }
        response = std::move(out.bytes);
        return true;
    }

private:
    std::string endpoint_;
    std::vector<std::string> bootstrapIps_;
};
#endif


}

std::unique_ptr<Upstream> makeDohUpstream(std::string name, const std::string& url,
                                          std::vector<std::string> bootstrapIps) {
    return std::make_unique<DohUpstream>(std::move(name), url, std::move(bootstrapIps));
}
