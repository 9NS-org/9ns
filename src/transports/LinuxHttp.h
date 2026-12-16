// Bounded HTTPS client 
#ifndef _WIN32
#pragma once

#include "core/Config.h"

#include <QByteArray>
#include <QHostAddress>
#include <QString>
#include <QUrl>

#include <curl/curl.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lh {

using Bytes = std::vector<uint8_t>;

struct Buffer {
    Bytes bytes;
    std::size_t limit;
};

inline std::size_t write(char* data, std::size_t size, std::size_t count, void* context) noexcept {
    auto& buffer = *static_cast<Buffer*>(context);
    if (size == 0) return 0;
    const std::size_t total = size * count;
    if (buffer.bytes.size() > buffer.limit || total > buffer.limit - buffer.bytes.size()) return 0;
    try {
        buffer.bytes.insert(buffer.bytes.end(), data, data + total);
    } catch (...) {
        return 0;
    }
    return total;
}

// Returns a validated
inline QUrl parseUrl(const std::string& raw) {
    if (raw.empty() || raw.find('\0') != std::string::npos) return {};
    const QUrl url = QUrl::fromEncoded(QByteArray::fromStdString(raw), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty() ||
        url.hasFragment() || url.authority().contains(QLatin1Char('@'))) {
        return {};
    }
    return url;
}

inline bool numericHost(const QString& host) {
    QHostAddress address(host);
    return !address.isNull();
}

inline bool request(const std::string& raw, const std::string& contentType, const Bytes* body,
                    const std::vector<std::string>& bootstrapIps, const UpstreamProxyConfig& proxy,
                    Buffer& out, long& status, std::string& error) {
    out.bytes.clear();
    status = 0;
    error.clear();
    auto fail = [&error, &out](const char* reason) {
        error = reason;
        out.bytes.clear();
        return false;
    };

    const QUrl url = parseUrl(raw);
    if (url.isEmpty()) return fail("invalid HTTPS URL");
    if (proxy.enabled && (proxy.type != "http" || proxy.port == 0 || proxy.address.empty())) {
        return fail("unsupported upstream proxy for HTTPS");
    }

    static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (initialized != CURLE_OK) return fail("cannot initialize HTTPS client");

    using Handle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
    using List = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;
    Handle handle(curl_easy_init(), curl_easy_cleanup);
    List headers(nullptr, curl_slist_free_all);
    List resolve(nullptr, curl_slist_free_all);
    if (!handle) return fail("cannot create HTTPS request");

    auto option = [&handle](CURLoption key, auto value) {
        return curl_easy_setopt(handle.get(), key, value) == CURLE_OK;
    };
    auto append = [](List& list, const std::string& text) {
        curl_slist* next = curl_slist_append(list.get(), text.c_str());
        if (!next) return false;
        list.release();
        list.reset(next);
        return true;
    };

    const QByteArray encoded = url.toEncoded();
    if (!option(CURLOPT_URL, encoded.constData()) ||
        !option(CURLOPT_PROTOCOLS_STR, "https") ||
        !option(CURLOPT_FOLLOWLOCATION, 0L) ||
        !option(CURLOPT_NOSIGNAL, 1L) ||
        !option(CURLOPT_SSL_VERIFYPEER, 1L) ||
        !option(CURLOPT_SSL_VERIFYHOST, 2L) ||
        !option(CURLOPT_CONNECTTIMEOUT_MS, 3000L) ||
        !option(CURLOPT_TIMEOUT_MS, body ? 5000L : 15000L) ||
        !option(CURLOPT_WRITEFUNCTION, &write) ||
        !option(CURLOPT_WRITEDATA, &out)) {
        return fail("cannot configure HTTPS request");
    }

    if (proxy.enabled) {
        const QHostAddress address(QString::fromStdString(proxy.address));
        if (address.isNull()) return fail("upstream proxy must use a numeric address");
        std::string proxyHost = address.toString().toStdString();
        if (proxyHost.find(':') != std::string::npos) proxyHost = "[" + proxyHost + "]";
        if (!option(CURLOPT_PROXY, proxyHost.c_str()) ||
            !option(CURLOPT_PROXYPORT, static_cast<long>(proxy.port)) ||
            !option(CURLOPT_PROXYTYPE, static_cast<long>(CURLPROXY_HTTP)) ||
            !option(CURLOPT_NOPROXY, "") ||
            !option(CURLOPT_PROXYUSERNAME, proxy.username.c_str()) ||
            !option(CURLOPT_PROXYPASSWORD, proxy.password.c_str())) {
            return fail("cannot configure upstream proxy");
        }
    } else {
        if (!option(CURLOPT_PROXY, "")) return fail("cannot disable environment proxy");
        if (!bootstrapIps.empty() && !numericHost(url.host())) {
            std::string entry = QUrl::toAce(url.host()).toStdString() + ":" +
                                std::to_string(url.port(443)) + ":";
            for (std::size_t i = 0; i < bootstrapIps.size(); ++i) {
                const QHostAddress ip(QString::fromStdString(bootstrapIps[i]));
                if (ip.isNull()) return fail("bootstrap IP must be numeric");
                std::string text = ip.toString().toStdString();
                if (text.find(':') != std::string::npos) text = "[" + text + "]";
                if (i) entry += ",";
                entry += text;
            }
            if (!append(resolve, entry) || !option(CURLOPT_RESOLVE, resolve.get())) {
                return fail("cannot pin bootstrap address");
            }
        }
    }

    if (!contentType.empty()) {
        if (!append(headers, "Accept: " + contentType) ||
            (body && !append(headers, "Content-Type: " + contentType)) ||
            !option(CURLOPT_HTTPHEADER, headers.get())) {
            return fail("cannot set HTTPS headers");
        }
    }
    if (body) {
        if (!option(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body->size())) ||
            !option(CURLOPT_POSTFIELDS, reinterpret_cast<const char*>(body->data()))) {
            return fail("cannot attach HTTPS request body");
        }
    }

    const CURLcode result = curl_easy_perform(handle.get());
    if (result != CURLE_OK) return fail(curl_easy_strerror(result));
    if (curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK || status != 200 ||
        out.bytes.empty()) {
        return fail("unexpected HTTPS response");
    }
    return true;
}

}  // namespace lh

#endif
