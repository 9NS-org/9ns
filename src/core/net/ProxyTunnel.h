#pragma once

#include <string>

#include "core/net/Net.h"
#include "core/config/Config.h"

void parseTunnelEndpoint(const std::string& address, uint16_t defaultPort,
                         std::string& host, uint16_t& port);
Socket openProxyTunnel(const UpstreamProxyConfig& proxy, const std::string& host,
                       uint16_t port, std::string& error);
bool winHttpProxyName(const UpstreamProxyConfig& proxy, uint16_t defaultPort, std::wstring& out,
                      std::string& error);
void applyWinHttpCredentials(void* request, const UpstreamProxyConfig& proxy);
