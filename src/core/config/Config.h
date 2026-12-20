#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct EdnsOptionConfig {
    uint16_t code = 0;
    std::string valueHex;
};


struct EdnsConfig {
    bool enabled = false;
    uint16_t payloadSize = 1232;
    bool clientSubnet = false;
    int clientSubnetPrefixV4 = 24;
    int clientSubnetPrefixV6 = 56;
    bool nsid = false;
    bool cookies = false;
    std::vector<EdnsOptionConfig> options;
};

// One upstream DNS server. Type is "plain", "doh", "doh3", "dot", "dnscrypt", "odoh" or "doq".
struct UpstreamConfig {
    std::string name;
    std::string type;
    std::string address;
    std::string stamp = {};  
    uint16_t port = 0;  // 0 uses default for the protocol
    std::vector<std::string> bootstrapIps = {};
    std::string sni = {};
    bool tlsVerify = true;
    std::string proxy = {};
    EdnsConfig edns = {};
};

// A server pool grouping multiple upstreams with a load balancing or redundancy strategy.
struct PoolConfig {
    std::string name;
    std::string strategy = "failover";  // "failover", "round_robin", "fastest", "random"
    std::vector<std::string> servers;
};

// One rule controlling routing based on hostname masks and actions.
struct RuleConfig {
    std::string name;
    std::vector<std::string> hostnames;  // masks like "*.example.com", "*", or domain names
    std::string pattern;                 // legacy single pattern support
    std::string action = "process";      // "process", "block", "bypass", "local"
    std::string blockMode = "nxdomain";  // "nxdomain", "null_ip", "refused", "drop"
    std::string target;                  // target upstream or pool name (for "process")
    std::string upstream;                // legacy field mapping to target
    std::string localIp;                 // static IP for "local" action
    std::string interfaceGuid;           // adapter binding; rejected by validateConfig (unsupported)
    std::string queryType;               // optional filter e.g. "A", "AAAA", "PTR"
    std::string dnssecMode = "default";  // "default", "force", "ignore"
    std::string hostsFile;               // path to local hosts file or blocklist
    bool isDefaultRule = false;          // protected last rule
};

struct ForwardProxyConfig {
    bool enabled = false;
    uint16_t port = 1080;
    std::string username;
    std::string password;
    uint16_t maxClients = 128;
    uint16_t idleTimeoutSeconds = 120;
    bool allowPlainHttp = true; 
};

struct UpstreamProxyConfig {
    bool enabled = false;
    std::string type = "socks5";
    std::string address;
    uint16_t port = 0;
    std::string username;
    std::string password;
};

struct Config {
    ForwardProxyConfig forwardProxy;
    UpstreamProxyConfig upstreamProxy;
    uint16_t listenPort = 53;
    std::size_t cacheEntries = 4096;  // 0 turns the reply cache off
    uint32_t minTtl = 0;              // 0 keeps upstream TTL
    uint32_t maxTtl = 86400;          // cap upstream TTL to at most 1 day
    uint32_t negativeTtl = 60;        // TTL for negative/NXDOMAIN caching
    bool systemDns = false;
    bool ipv6Loopback = true;
    bool preventDnsLeaks = true;
    bool clearDnsCacheOnChange = false;
    bool interceptInjectedDns = false;
    bool blockSystemDnsTcp = false;
    bool captivePortalAndLocalBypass = false;
    bool dnssecValidation = true;
    std::vector<std::string> dnssecRootDs = {
        ". IN DS 19036 8 2 49AAC11D7B6F6446702E54A1607371607A1A41855200FD2CE1CDDE32F24E8FB5",
        ". IN DS 20326 8 2 E06D44B80B8F1D39A95C0B0D7C65D08458E880409BBC683457104237C7F8EC8D",
        ". IN DS 38696 8 2 683D2D0ACB8C9B712A1948B27F741219298D0A450D612C483AF444A4C0FB2B16"};
    bool autostart = false;
    bool closeToTray = true;
    std::string defaultTarget;
    std::string defaultUpstream;
    std::vector<UpstreamConfig> upstreams;
    std::vector<PoolConfig> pools;
    std::vector<RuleConfig> rules;
    std::string logFile;
    std::string logLevel = "info";
    bool firstStartWizard = false;
    static constexpr int maxConcurrentChecks = 64;
    std::string testHostname = "example.com";
    int concurrentServerChecks = 10;
};

void ensureDefaultRule(Config& config);
std::vector<UpstreamConfig> publicDnsPresets();
Config defaultConfig();
Config loadConfig(const std::filesystem::path& path);
void validateConfig(const Config& config);
void renameTargetReferences(Config& config, const std::string& oldName, const std::string& newName);
void saveConfig(const std::filesystem::path& path, const Config& config);
bool sameConfiguration(const Config& a, const Config& b);
