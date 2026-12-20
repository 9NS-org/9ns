// ODoH fetch support implementation.

#include "transports/OdohHttp.h"

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#else
#include "core/net/LinuxHttp.h"
#endif

#include <string>
#include <vector>

#include "core/shared/Text.h"
#include "core/net/ProxyTunnel.h"

#pragma comment(lib, "winhttp.lib")

namespace odoh_detail {

constexpr int kTimeoutMs = 3000;
constexpr size_t kMaxHttpReply = 65535;

#ifdef _WIN32
class WinHttpHandle {
public:
    explicit WinHttpHandle(HINTERNET handle) : handle_(handle) {}
    ~WinHttpHandle() {
        if (handle_) {
            WinHttpCloseHandle(handle_);
        }
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;

    HINTERNET get() const { return handle_; }
    void reset(HINTERNET handle) {
        if (handle_) {
            WinHttpCloseHandle(handle_);
        }
        handle_ = handle;
    }

private:
    HINTERNET handle_;
};
#endif
#ifdef _WIN32
bool parseUrl(const std::string& url, Url& out, std::string& error) {
    const std::wstring wide = widen(url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wide.c_str(), static_cast<DWORD>(wide.size()), 0, &parts)) {
        error = "ODoH URL '" + url + "' is not valid";
        return false;
    }
    if (parts.nScheme != INTERNET_SCHEME_HTTPS) {
        error = "ODoH URL '" + url + "' must use https";
        return false;
    }
    out.host.assign(parts.lpszHostName, parts.dwHostNameLength);
    out.host8.assign(url.begin(), url.end());
    out.port = parts.nPort;
    out.path.clear();
    if (parts.dwUrlPathLength > 0) {
        out.path.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
    }
    if (parts.dwExtraInfoLength > 0) {
        out.path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    }
    if (out.path.empty()) {
        out.path = L"/";
    }
    out.host8 = std::string(out.host.begin(), out.host.end());
    out.path8 = std::string(out.path.begin(), out.path.end());
    return true;
}
#else
// Splits an https URL into host, port and path without the Windows URL parser.
bool parseUrl(const std::string& raw, Url& out, std::string& error) {
    const QUrl url = lh::parseUrl(raw);
    if (url.isEmpty()) {
        error = "ODoH URL '" + raw + "' is not valid";
        return false;
    }
    out.host8 = url.host().toStdString();
    out.port = static_cast<unsigned short>(url.port(443));
    out.path8 = url.path(QUrl::FullyEncoded).toStdString();
    if (out.path8.empty()) out.path8 = "/";
    if (url.hasQuery()) out.path8 += "?" + url.query(QUrl::FullyEncoded).toStdString();
    out.host = widen(out.host8);
    out.path = widen(out.path8);
    return true;
}
#endif

// Percent-encodes a value for use in a query string.
std::string urlEncode(const std::string& value) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 15]);
        }
    }
    return out;
}
#ifdef _WIN32
bool httpRequest(const Url& url, const std::wstring& method, const std::string& contentType,
                 const std::vector<uint8_t>* body, const std::vector<std::string>& bootstrapIps,
                 const UpstreamProxyConfig& proxy, unsigned long& status, std::vector<uint8_t>& reply,
                 std::string& error) {
    std::wstring proxyName;
    const bool proxied = winHttpProxyName(proxy, 8080, proxyName, error);
    if (proxy.enabled && !proxied) return false;
    WinHttpHandle session(WinHttpOpen(L"9NS/1.0",
                                      proxied ? WINHTTP_ACCESS_TYPE_NAMED_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
                                      proxied ? proxyName.c_str() : WINHTTP_NO_PROXY_NAME,
                                      WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.get()) {
        error = "cannot open HTTP session (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    WinHttpSetTimeouts(session.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
    std::wstring bootstrapHost;
    if (!bootstrapIps.empty() && !proxied) {
        bootstrapHost = widen(bootstrapIps.front());
    }
    WinHttpHandle conn(WinHttpConnect(session.get(), url.host.c_str(), url.port, 0));
    if (!conn.get()) {
        error = "cannot connect to ODoH server (error " + std::to_string(GetLastError()) + ")";
        return false;
    }

    WinHttpHandle request(WinHttpOpenRequest(conn.get(), method.c_str(), url.path.c_str(), nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             WINHTTP_FLAG_SECURE));
    if (!request.get()) {
        error = "cannot open ODoH request (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (proxied) applyWinHttpCredentials(request.get(), proxy);
    DWORD http2Flag = WINHTTP_PROTOCOL_FLAG_HTTP2;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2Flag, sizeof(http2Flag));

    if (!bootstrapHost.empty() &&
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_RESOLUTION_HOSTNAME, bootstrapHost.data(),
                          static_cast<DWORD>((bootstrapHost.size() + 1) * sizeof(wchar_t)))) {
        conn.reset(WinHttpConnect(session.get(), bootstrapHost.c_str(), url.port, 0));
        if (!conn.get()) {
            error = "cannot connect to ODoH server (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        request.reset(WinHttpOpenRequest(conn.get(), method.c_str(), url.path.c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         WINHTTP_FLAG_SECURE));
        if (!request.get()) {
            error = "cannot open ODoH request (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        WinHttpSetOption(request.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2Flag, sizeof(http2Flag));
    }

    const std::wstring headers = widen("Content-Type: " + contentType + "\r\nAccept: " + contentType +
                                       "\r\nHost: " + url.host8 + "\r\n");
    const DWORD size = body ? static_cast<DWORD>(body->size()) : 0;
    LPVOID buffer = body ? const_cast<uint8_t*>(body->data()) : nullptr;
    if (!WinHttpSendRequest(request.get(), headers.c_str(), static_cast<DWORD>(-1L), buffer, size, size, 0)) {
        error = "cannot send ODoH request (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (!WinHttpReceiveResponse(request.get(), nullptr)) {
        error = "no ODoH reply (error " + std::to_string(GetLastError()) + ")";
        return false;
    }

    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
        error = "cannot read ODoH reply status (error " + std::to_string(GetLastError()) + ")";
        return false;
    }

    reply.clear();
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &available)) {
            error = "cannot read ODoH reply (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        if (available == 0) {
            break;
        }
        if (reply.size() + available > kMaxHttpReply) {
            error = "ODoH reply is too large";
            return false;
        }
        const size_t offset = reply.size();
        reply.resize(offset + available);
        DWORD read = 0;
        if (!WinHttpReadData(request.get(), reply.data() + offset, available, &read)) {
            error = "cannot read ODoH reply data (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        reply.resize(offset + read);
    }
    return true;
}
#else
bool httpRequest(const Url& url, const std::wstring& method, const std::string& contentType,
                 const std::vector<uint8_t>* body, const std::vector<std::string>& bootstrapIps,
                 const UpstreamProxyConfig& proxy, unsigned long& status, std::vector<uint8_t>& reply,
                 std::string& error) {
    if ((method == L"POST") != (body != nullptr)) {
        error = "invalid ODoH request method";
        return false;
    }
    std::string host = url.host8;
    if (host.find(':') != std::string::npos) host = "[" + host + "]";
    const std::string target = "https://" + host + ":" + std::to_string(url.port) + url.path8;
    lh::Buffer out{{}, kMaxHttpReply};
    long code = 0;
    const bool ok = lh::request(target, contentType, body, bootstrapIps, proxy, out, code, error);
    status = static_cast<unsigned long>(code);
    reply = std::move(out.bytes);
    return ok;
}
#endif

}
