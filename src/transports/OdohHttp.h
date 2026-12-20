#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/config/Config.h"
namespace odoh_detail {

struct Url {
    std::wstring host;
    std::wstring path;
    std::string host8;
    std::string path8;
    unsigned short port = 443;
};

bool parseUrl(const std::string& url, Url& out, std::string& error);
std::string urlEncode(const std::string& value);
bool httpRequest(const Url& url, const std::wstring& method, const std::string& contentType,
                 const std::vector<uint8_t>* body, const std::vector<std::string>& bootstrapIps,
                 const UpstreamProxyConfig& proxy, unsigned long& status, std::vector<uint8_t>& reply,
                 std::string& error);

}
