#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <QtTest>
#include <nlohmann/json.hpp>
#include "core/config/Config.h"
#include "core/resolver/Rules.h"
#include "core/wire/DnsMessage.h"

#ifndef NS9_SOURCE_DIR
#error "NS9_SOURCE_DIR must point at the repository root"
#endif

namespace {

using json = nlohmann::json;

struct InventoryKeys {
    std::vector<std::string> root;
    std::vector<std::string> forwardProxy;
    std::vector<std::string> upstreamProxy;
};

std::string readInventory() {
    std::ifstream file(std::filesystem::path(NS9_SOURCE_DIR) / "docs/architecture/feature-inventory.md");
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}
std::string rowKey(const std::string& line) {
    const size_t first = line.find('`');
    if (first == std::string::npos) return {};
    const size_t second = line.find('`', first + 1);
    if (second == std::string::npos) return {};
    return line.substr(first + 1, second - first - 1);
}

InventoryKeys parseInventory(const std::string& text) {
    InventoryKeys keys;
    std::istringstream stream(text);
    std::string line;
    bool inConfigSection = false;
    int subTable = 0;
    while (std::getline(stream, line)) {
        if (line.rfind("## 1.", 0) == 0) inConfigSection = true;
        else if (line.rfind("## 2.", 0) == 0) inConfigSection = false;
        if (!inConfigSection) continue;
        if (line.rfind("### 5.", 0) == 0) subTable = 5;
        else if (line.rfind("### 6.", 0) == 0) subTable = 6;
        else if (line.rfind("### Root", 0) == 0) subTable = 0;
        if (line.rfind("| CFG-", 0) != 0) continue;
        const std::string key = rowKey(line);
        if (key.empty()) continue;
        if (subTable == 5) keys.forwardProxy.push_back(key);
        else if (subTable == 6) keys.upstreamProxy.push_back(key);
        else keys.root.push_back(key);
    }
    return keys;
}

Config fullyPopulatedConfig() {
    Config config = defaultConfig();
    config.testHostname = "parity.example";
    config.concurrentServerChecks = 7;
    config.listenPort = 5353;
    config.cacheEntries = 512;
    config.minTtl = 30;
    config.maxTtl = 3600;
    config.negativeTtl = 45;
    config.systemDns = true;
    config.ipv6Loopback = false;
    config.preventDnsLeaks = false;
    config.clearDnsCacheOnChange = true;
    config.interceptInjectedDns = true;
    config.blockSystemDnsTcp = true;
    config.captivePortalAndLocalBypass = true;
    config.dnssecValidation = false;
    config.dnssecRootDs = {". IN DS 20326 8 2 E06D44B80B8F1D39A95C0B0D7C65D08458E880409BBC683457104237C7F8EC8D"};
    config.autostart = true;
    config.closeToTray = false;
    config.defaultTarget = "parity-upstream";
    config.defaultUpstream = "parity-upstream";
    config.logFile = "parity.log";
    config.logLevel = "debug";
    config.firstStartWizard = true;

    UpstreamConfig upstream;
    upstream.name = "parity-upstream";
    upstream.type = "plain";
    upstream.address = "127.0.0.1:5354";
    config.upstreams = {upstream};

    PoolConfig pool;
    pool.name = "parity-pool";
    pool.strategy = "round_robin";
    pool.servers = {"parity-upstream"};
    config.pools = {pool};

    RuleConfig rule;
    rule.name = "parity-rule";
    rule.hostnames = {"*.parity.example"};
    rule.action = "process";
    rule.target = "parity-upstream";
    config.rules = {rule};
    ensureDefaultRule(config);

    config.forwardProxy.enabled = true;
    config.forwardProxy.port = 1081;
    config.forwardProxy.username = "user";
    config.forwardProxy.password = "pass";
    config.forwardProxy.maxClients = 64;
    config.forwardProxy.idleTimeoutSeconds = 30;
    config.forwardProxy.allowPlainHttp = false;

    config.upstreamProxy.enabled = true;
    config.upstreamProxy.type = "http";
    config.upstreamProxy.address = "127.0.0.1";
    config.upstreamProxy.port = 8080;
    config.upstreamProxy.username = "proxy-user";
    config.upstreamProxy.password = "proxy-pass";
    return config;
}

}  // namespace

class TestFeatureParity : public QObject {
    Q_OBJECT

private slots:
    void inventoryIsParsable() {
        const InventoryKeys keys = parseInventory(readInventory());
        QCOMPARE(keys.root.size(), size_t{28});          // CFG-01 … CFG-28
        QCOMPARE(keys.forwardProxy.size(), size_t{7});   // CFG-27a … CFG-27g
        QCOMPARE(keys.upstreamProxy.size(), size_t{6});  // CFG-28a … CFG-28f
    }

    void configKeySetMatchesInventory() {
        const InventoryKeys keys = parseInventory(readInventory());
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path path =
            std::filesystem::path(dir.path().toStdString()) / "config.json";
        const Config config = fullyPopulatedConfig();
        saveConfig(path, config);
        std::ifstream file(path);
        const json document = json::parse(file);
        for (const std::string& key : keys.root) {
            QVERIFY2(document.contains(key), ("CFG: root key missing from config.json: " + key).c_str());
        }
        for (const std::string& key : keys.forwardProxy) {
            QVERIFY2(document.contains("forward_proxy") && document["forward_proxy"].contains(key),
                     ("CFG-27: forward_proxy key missing: " + key).c_str());
        }
        for (const std::string& key : keys.upstreamProxy) {
            QVERIFY2(document.contains("upstream_proxy") && document["upstream_proxy"].contains(key),
                     ("CFG-28: upstream_proxy key missing: " + key).c_str());
        }
        std::set<std::string> documented(keys.root.begin(), keys.root.end());
        for (const auto& item : document.items()) {
            QVERIFY2(documented.count(item.key()) == 1,
                     ("CFG: undocumented root key written: " + item.key()).c_str());
        }
        const std::set<std::string> documentedForward(keys.forwardProxy.begin(),
                                                      keys.forwardProxy.end());
        for (const auto& item : document["forward_proxy"].items()) {
            QVERIFY2(documentedForward.count(item.key()) == 1,
                     ("CFG-27: undocumented key written: " + item.key()).c_str());
        }
        const std::set<std::string> documentedUpstream(keys.upstreamProxy.begin(),
                                                       keys.upstreamProxy.end());
        for (const auto& item : document["upstream_proxy"].items()) {
            QVERIFY2(documentedUpstream.count(item.key()) == 1,
                     ("CFG-28: undocumented key written: " + item.key()).c_str());
        }
    }

    void configRoundTrips() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::filesystem::path path =
            std::filesystem::path(dir.path().toStdString()) / "config.json";
        const Config config = fullyPopulatedConfig();
        saveConfig(path, config);
        const Config loaded = loadConfig(path);
        QVERIFY2(sameConfiguration(config, loaded), "CFG: save/load changed the configuration");
    }

    void validationNamesTheField() {
        Config config = fullyPopulatedConfig();
        config.listenPort = 0;
        bool threw = false;
        try {
            validateConfig(config);
        } catch (const std::exception& error) {
            threw = true;
            QVERIFY2(std::string(error.what()).find("listen_port") != std::string::npos,
                     ("CFG-03: validation error does not name listen_port: " + std::string(error.what())).c_str());
        }
        QVERIFY(threw);
    }
    void numbersAreFeatures() {
        const Config config;
        QCOMPARE(config.cacheEntries, size_t{4096});
        QCOMPARE(config.concurrentServerChecks, 10);
        QCOMPARE(Config::maxConcurrentChecks, 64); 
        QCOMPARE(config.forwardProxy.maxClients, uint16_t{128});
        QCOMPARE(config.forwardProxy.idleTimeoutSeconds, uint16_t{120});
    }
    void ruleMasksAndPrecedence() {
        RuleConfig wildcard;
        wildcard.name = "wildcard";
        wildcard.hostnames = {"*.example.com"};
        wildcard.action = "block";
        RuleConfig exact;
        exact.name = "exact";
        exact.hostnames = {"host.example.com"};
        exact.action = "local";
        exact.localIp = "10.0.0.1";
        RuleConfig ipv6Only;
        ipv6Only.name = "aaaa-only";
        ipv6Only.hostnames = {"typed.other.test"};
        ipv6Only.queryType = "AAAA";
        ipv6Only.action = "block";
        Config config;
        config.rules = {exact, wildcard, ipv6Only};
        config.firstStartWizard = true;
        ensureDefaultRule(config);
        const Rules rules(config.rules);

        QVERIFY2(rules.find("host.example.com", dns::kTypeA) != nullptr &&
                     rules.find("host.example.com", dns::kTypeA)->name == "exact",
                 "RUL-08: first match wins — the exact rule listed first must win");
        QVERIFY2(rules.find("other.example.com", dns::kTypeA) != nullptr &&
                     rules.find("other.example.com", dns::kTypeA)->name == "wildcard",
                 "RUL-03: wildcard must match a subdomain");
        QVERIFY2(rules.find("typed.other.test", dns::kTypeA) == nullptr ||
                     rules.find("typed.other.test", dns::kTypeA)->name != "aaaa-only",
                 "RUL-05: AAAA-only rule must not match an A query");
        QVERIFY2(rules.find("typed.other.test", dns::kTypeAaaa) != nullptr &&
                     rules.find("typed.other.test", dns::kTypeAaaa)->name == "aaaa-only",
                 "RUL-05: AAAA-only rule must match an AAAA query");
        QVERIFY2(rules.find("unmatched.test", dns::kTypeA) != nullptr &&
                     rules.find("unmatched.test", dns::kTypeA)->isDefaultRule,
                 "RUL-08: the protected default rule is the last match");
    }
    void wireRoundTrip() {
        const dns::Bytes query = dns::makeQuery(0x1234, "wire.example", dns::kTypeA);
        dns::Query parsed;
        QVERIFY2(dns::parseQuery(query, parsed), "WIRE-01: a well-formed query must parse");
        QCOMPARE(parsed.name, std::string("wire.example"));
        QCOMPARE(parsed.type, dns::kTypeA);

        const dns::Bytes refused = dns::makeErrorResponse(query, parsed, dns::kRcodeRefused);
        uint8_t rcode = 0;
        QVERIFY2(dns::responseCode(refused, rcode), "WIRE-05: error response must carry a header");
        QCOMPARE(rcode, uint8_t{dns::kRcodeRefused});
        QVERIFY2(dns::isResponseFor(refused, query), "WIRE-05: error response must echo the question");
        QVERIFY2(dns::isResponseFor(refused, 0x1234), "WIRE-02: response id must equal the query id");
        QVERIFY2(!dns::isResponseFor(refused, 0x1235), "WIRE-02: a foreign id must be rejected");

        const dns::Bytes nullIp = dns::makeNullIpResponse(query, parsed);
        QVERIFY2(dns::responseCode(nullIp, rcode), "WIRE-06: null_ip response must carry a header");
        QCOMPARE(rcode, uint8_t{dns::kRcodeNoError});
        dns::ParsedMessage message;
        QVERIFY2(dns::parseMessage(nullIp, message), "WIRE-06: null_ip response must parse");
        QCOMPARE(message.answers.size(), size_t{1});
        QCOMPARE(message.answers.front().rdata.size(), size_t{4});
        QCOMPARE(message.answers.front().rdata[0], uint8_t{0});
    }
};

QTEST_GUILESS_MAIN(TestFeatureParity)
#include "test_featureparity.moc"
