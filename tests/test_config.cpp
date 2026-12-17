// Config parsing, validation, round-trip and legacy NextDNS rejection.
// Offline only: everything happens inside a QTemporaryDir.

#include <QtTest/QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "core/Config.h"

namespace {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

}  // namespace

class TestConfig : public QObject {
    Q_OBJECT

private slots:
    void defaultConfigIsValidAndRoundTrips();
    void everyRemainingProtocolRoundTrips();
    void poolsAndRulesRoundTrip();
    void proxyBlocksRoundTrip();
    void proxyDefaultsAreOffAndOmitted();
    void forwardProxyTuningRoundTrip();
    void proxyValidationRejectsBadValues();
    void typeScopedBlockModesRoundTrip();
    void upstreamProxyRefusesLeakingTransports();
    void missingFileYieldsDefaults();
    void invalidJsonThrows();
    void nextDnsTypeIsRejectedEvenWithStamp();
    void nextDnsTypeIsRejectedWhenUnused();
    void legacyNextDnsKeysAreRejectedEvenWhenEmptyOrNull();
    void staleTypeListMentionsOdohAndDoq();
    void exampleConfigHasNoNextDns();
    void renameUpdatesAllAliases();
    void renameKeepsUnrelatedReferences();
    void interfaceBoundRulesAreRejectedByName();
    void interfaceBoundRulesBlockLoadAndSave();
    void generalDnsOptions();
    void ednsRoundTripsThroughJson();
    void configsWithoutEdnsLoadWithDefaults();
    void saveKeepsUnknownUpstreamData();
    void validateRejectsBadEdns();
    void completedWizardRoundTrip() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const auto p = std::filesystem::path(d.path().toStdWString()) / "config.json";
        saveConfig(p, defaultConfig());
        auto j = QJsonDocument::fromJson(QByteArray::fromStdString(readFile(p))).object();
        QVERIFY(!j.value("First start wizard").toBool());
        j["First start wizard"] = true;
        writeFile(p, QJsonDocument(j).toJson().toStdString());
        auto c = loadConfig(p);
        QCOMPARE(c.rules.size(), size_t(1));
        QCOMPARE(c.rules.back().name, std::string("Default"));
        QVERIFY(c.rules.back().hostnames == std::vector<std::string>{"*"});
        QCOMPARE(c.rules.back().action, std::string("process"));
        QVERIFY(c.rules.back().target.empty() && c.rules.back().upstream.empty());
        c.rules.back().name = "My route";
        saveConfig(p, c);
        const auto copy = loadConfig(p);
        QCOMPARE(copy.rules.size(), size_t(1));
        QCOMPARE(copy.rules.back().name, std::string("My route"));
        QVERIFY(QJsonDocument::fromJson(QByteArray::fromStdString(readFile(p))).object()
                    .value("First start wizard").toBool());
        c.rules.push_back(c.rules.back());
        QVERIFY_EXCEPTION_THROWN(validateConfig(c), std::runtime_error);
        c.rules.resize(1);
        c.rules.insert(c.rules.begin(), RuleConfig{});
        c.rules.front().hostnames = {"ordinary.test"};
        QVERIFY_EXCEPTION_THROWN(validateConfig(c), std::runtime_error);
    }

    void rootDsDefaults() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const auto path = QFile(d.path()).filesystemFileName() / "roots.json";
        const QJsonArray expected{
            ". IN DS 19036 8 2 49AAC11D7B6F6446702E54A1607371607A1A41855200FD2CE1CDDE32F24E8FB5",
            ". IN DS 20326 8 2 E06D44B80B8F1D39A95C0B0D7C65D08458E880409BBC683457104237C7F8EC8D",
            ". IN DS 38696 8 2 683D2D0ACB8C9B712A1948B27F741219298D0A450D612C483AF444A4C0FB2B16"};
        auto read = [&] {
            return QJsonDocument::fromJson(QByteArray::fromStdString(readFile(path))).object();
        };
        saveConfig(path, defaultConfig());
        auto j = read();
        QCOMPARE(j.value("dnssec_root_ds").toArray(), expected);
        j.remove("dnssec_root_ds");
        writeFile(path, QJsonDocument(j).toJson().toStdString());
        saveConfig(path, loadConfig(path));
        QCOMPARE(read().value("dnssec_root_ds").toArray(), expected);
        for (const auto& records : {QJsonArray{}, QJsonArray{expected.at(1)}}) {
            j["dnssec_root_ds"] = records;
            writeFile(path, QJsonDocument(j).toJson().toStdString());
            saveConfig(path, loadConfig(path));
            QCOMPARE(read().value("dnssec_root_ds").toArray(), records);
        }
        j["dnssec_root_ds"] = true;
        writeFile(path, QJsonDocument(j).toJson().toStdString());
        QVERIFY_EXCEPTION_THROWN(loadConfig(path), std::runtime_error);
    }

    void invalidChecks() {
        auto c = defaultConfig();
        for (const auto* host : {"", "a..b", "-abc.test", "a-.test", "https://a", "*", "a b"}) {
            c.testHostname = host;
            QVERIFY_EXCEPTION_THROWN(validateConfig(c), std::runtime_error);
        }
        c.testHostname = std::string(64, 'x') + ".test";
        QVERIFY_EXCEPTION_THROWN(validateConfig(c), std::runtime_error);
        c.testHostname = "probe.example";
        for (int n : {0, -1, 65}) {
            c.concurrentServerChecks = n;
            QVERIFY_EXCEPTION_THROWN(validateConfig(c), std::runtime_error);
        }
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const auto p = std::filesystem::path(d.path().toStdWString()) / "config.json";
        saveConfig(p, defaultConfig());
        auto obj = QJsonDocument::fromJson(QByteArray::fromStdString(readFile(p))).object();
        obj.remove("concurrent_server_checks");
        obj.remove("test_hostname");
        const auto base = QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
        writeFile(p, base);
        QCOMPARE(loadConfig(p).concurrentServerChecks, 10);
        QCOMPARE(loadConfig(p).testHostname, std::string("example.com"));
        for (auto n : {"2.5", "4294967297", "true", "0"}) {
            auto raw = base;
            raw.insert(1, std::string("\"concurrent_server_checks\":") + n + ",");
            writeFile(p, raw);
            QVERIFY_EXCEPTION_THROWN(loadConfig(p), std::runtime_error);
        }
    }

    void checkPreferences() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const auto p = std::filesystem::path(d.path().toStdWString()) / "config.json";
        saveConfig(p, defaultConfig());
        auto j = QJsonDocument::fromJson(QByteArray::fromStdString(readFile(p))).object();
        QCOMPARE(j.value("test_hostname").toString(), QStringLiteral("example.com"));
        QCOMPARE(j.value("concurrent_server_checks").toInt(), 10);
        j["test_hostname"] = QStringLiteral("probe.example");
        j["concurrent_server_checks"] = 3;
        writeFile(p, QJsonDocument(j).toJson().toStdString());
        auto c = loadConfig(p);
        QVERIFY(!sameConfiguration(c, defaultConfig()));
        saveConfig(p, c);
        QCOMPARE(QJsonDocument::fromJson(QByteArray::fromStdString(readFile(p))).object(), j);
    }
};

void TestConfig::defaultConfigIsValidAndRoundTrips() {
    const Config config = defaultConfig();
    QVERIFY(!config.upstreams.empty());
    validateConfig(config);  // must not throw

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";

    saveConfig(path, config);
    const Config loaded = loadConfig(path);
    QCOMPARE(loaded.defaultTarget, config.defaultTarget);
    QCOMPARE(loaded.upstreams.size(), config.upstreams.size());
    QCOMPARE(loaded.upstreams.front().name, config.upstreams.front().name);
    QCOMPARE(loaded.upstreams.front().type, config.upstreams.front().type);
    QCOMPARE(loaded.upstreams.front().address, config.upstreams.front().address);
}

void TestConfig::everyRemainingProtocolRoundTrips() {
    const std::vector<std::string> types = {"plain", "doh", "dot", "dnscrypt", "odoh", "doq"};
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const std::string& type : types) {
        Config config;
        UpstreamConfig up;
        up.name = "up-" + type;
        up.type = type;
        up.address = (type == "plain") ? "8.8.8.8" : (type == "dot") ? "8.8.8.8" : "https://example.test/dns-query";
        if (type == "dnscrypt") {
            up.stamp = "sdns://AQAAAAAAAAAAAAAAAAAAAAA";  // placeholder, validate does not parse stamps
        }
        config.upstreams.push_back(up);
        config.defaultTarget = up.name;
        config.defaultUpstream = up.name;
        validateConfig(config);

        const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / (type + ".json");
        saveConfig(path, config);
        const Config loaded = loadConfig(path);
        QCOMPARE(loaded.upstreams.size(), size_t(1));
        QCOMPARE(loaded.upstreams.front().type, type);
    }
}

void TestConfig::proxyBlocksRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "proxy.json";

    Config config = defaultConfig();
    config.forwardProxy.enabled = true;
    config.forwardProxy.port = 1081;
    config.forwardProxy.username = "user";
    config.forwardProxy.password = "secret";
    config.upstreamProxy.enabled = true;
    config.upstreamProxy.type = "http";
    config.upstreamProxy.address = "proxy.corp.test";
    config.upstreamProxy.port = 8080;
    config.upstreamProxy.username = "user";
    config.upstreamProxy.password = "secret";
    validateConfig(config);
    saveConfig(path, config);

    const Config loaded = loadConfig(path);
    QVERIFY(loaded.forwardProxy.enabled);
    QCOMPARE(loaded.forwardProxy.port, uint16_t(1081));
    QCOMPARE(loaded.forwardProxy.username, std::string("user"));
    QCOMPARE(loaded.forwardProxy.password, std::string("secret"));
    QVERIFY(loaded.upstreamProxy.enabled);
    QCOMPARE(loaded.upstreamProxy.type, std::string("http"));
    QCOMPARE(loaded.upstreamProxy.address, std::string("proxy.corp.test"));
    QCOMPARE(loaded.upstreamProxy.port, uint16_t(8080));
}

void TestConfig::proxyDefaultsAreOffAndOmitted() {
    // A default config must not gain proxy keys, so existing installs are unaffected.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "default.json";
    Config config = defaultConfig();
    validateConfig(config);
    saveConfig(path, config);
    const std::string text = readFile(path);
    QVERIFY(text.find("forward_proxy") == std::string::npos);
    QVERIFY(text.find("upstream_proxy") == std::string::npos);
    QVERIFY(!loadConfig(path).forwardProxy.enabled);
    QVERIFY(!loadConfig(path).upstreamProxy.enabled);
}

void TestConfig::forwardProxyTuningRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.path().toStdString() + "/config.json";
    Config config = defaultConfig();
    config.forwardProxy.enabled = true;
    config.forwardProxy.maxClients = 64;
    config.forwardProxy.idleTimeoutSeconds = 300;
    config.forwardProxy.allowPlainHttp = false;
    validateConfig(config);
    saveConfig(path, config);
    const Config loaded = loadConfig(path);
    QCOMPARE(loaded.forwardProxy.maxClients, uint16_t(64));
    QCOMPARE(loaded.forwardProxy.idleTimeoutSeconds, uint16_t(300));
    QCOMPARE(loaded.forwardProxy.allowPlainHttp, false);

    Config bad = config;
    bad.forwardProxy.maxClients = 0;
    QVERIFY_EXCEPTION_THROWN(validateConfig(bad), std::runtime_error);
    bad.forwardProxy.maxClients = 64;
    bad.forwardProxy.idleTimeoutSeconds = 4;
    QVERIFY_EXCEPTION_THROWN(validateConfig(bad), std::runtime_error);
}

void TestConfig::proxyValidationRejectsBadValues() {
    // The proxy port must not collide with the DNS listener.
    Config collision = defaultConfig();
    collision.forwardProxy.enabled = true;
    collision.forwardProxy.port = collision.listenPort;
    QVERIFY_EXCEPTION_THROWN(validateConfig(collision), std::runtime_error);

    // Half-set credentials are a configuration error, not a silent downgrade to no auth.
    Config halfCredentials = defaultConfig();
    halfCredentials.forwardProxy.username = "user";
    QVERIFY_EXCEPTION_THROWN(validateConfig(halfCredentials), std::runtime_error);

    Config halfUpstream = defaultConfig();
    halfUpstream.upstreamProxy.password = "secret";
    QVERIFY_EXCEPTION_THROWN(validateConfig(halfUpstream), std::runtime_error);

    Config badType = defaultConfig();
    badType.upstreamProxy.type = "socks4";
    QVERIFY_EXCEPTION_THROWN(validateConfig(badType), std::runtime_error);

    Config emptyAddress = defaultConfig();
    emptyAddress.upstreamProxy.enabled = true;
    emptyAddress.upstreamProxy.type = "socks5";
    QVERIFY_EXCEPTION_THROWN(validateConfig(emptyAddress), std::runtime_error);

    Config zeroPort = defaultConfig();
    zeroPort.forwardProxy.enabled = true;
    zeroPort.forwardProxy.port = 0;
    QVERIFY_EXCEPTION_THROWN(validateConfig(zeroPort), std::runtime_error);
}

void TestConfig::typeScopedBlockModesRoundTrip() {
    const std::vector<std::string> modes = {"nxdomain", "null_ip", "refused", "drop"};
    const std::vector<std::string> types = {"A", "AAAA"};
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    for (const std::string& mode : modes) {
        for (const std::string& type : types) {
            Config config = defaultConfig();
            RuleConfig rule;
            rule.name = "family-block";
            rule.hostnames = {"blocked.example"};
            rule.action = "block";
            rule.blockMode = mode;
            rule.queryType = type;
            config.rules.push_back(rule);
            validateConfig(config);

            const auto path = std::filesystem::path(dir.path().toStdString()) / (mode + "-" + type + ".json");
            saveConfig(path, config);
            const Config loaded = loadConfig(path);
            QCOMPARE(loaded.rules.size(), size_t(1));
            QCOMPARE(loaded.rules.front().action, std::string("block"));
            QCOMPARE(loaded.rules.front().blockMode, mode);
            QCOMPARE(loaded.rules.front().queryType, type);
        }
    }
}

void TestConfig::upstreamProxyRefusesLeakingTransports() {
    for (const std::string& proxyType : {std::string("socks5"), std::string("http")}) {
        Config plainProxy = defaultConfig();
        plainProxy.upstreams.clear();
        UpstreamConfig plain;
        plain.name = "plain";
        plain.type = "plain";
        plain.address = "1.1.1.1";
        plainProxy.upstreams.push_back(plain);
        plainProxy.defaultTarget = plain.name;
        plainProxy.defaultUpstream = plain.name;
        plainProxy.upstreamProxy.enabled = true;
        plainProxy.upstreamProxy.type = proxyType;
        plainProxy.upstreamProxy.address = "proxy.corp.test";
        plainProxy.upstreamProxy.port = proxyType == "http" ? 8080 : 1080;
        validateConfig(plainProxy);
    }

    Config config = defaultConfig();
    config.upstreams.clear();
    UpstreamConfig doq;
    doq.name = "leaky";
    doq.type = "doq";
    doq.address = "quic.example.test";
    config.upstreams.push_back(doq);
    config.defaultTarget = doq.name;
    config.defaultUpstream = doq.name;
    config.upstreamProxy.enabled = true;
    config.upstreamProxy.type = "socks5";
    config.upstreamProxy.address = "proxy.corp.test";
    config.upstreamProxy.port = 1080;
    QVERIFY_EXCEPTION_THROWN(validateConfig(config), std::runtime_error);

    Config dnscryptProxy = defaultConfig();
    dnscryptProxy.upstreams.clear();
    UpstreamConfig dnscrypt;
    dnscrypt.name = "dnscrypt";
    dnscrypt.type = "dnscrypt";
    dnscrypt.address = "2.dnscrypt-cert.example.test";
    dnscryptProxy.upstreams.push_back(dnscrypt);
    dnscryptProxy.defaultTarget = dnscrypt.name;
    dnscryptProxy.defaultUpstream = dnscrypt.name;
    dnscryptProxy.upstreamProxy.enabled = true;
    dnscryptProxy.upstreamProxy.type = "socks5";
    dnscryptProxy.upstreamProxy.address = "proxy.corp.test";
    dnscryptProxy.upstreamProxy.port = 1080;
    QVERIFY_EXCEPTION_THROWN(validateConfig(dnscryptProxy), std::runtime_error);

    // DoH needs an HTTP proxy: WinHTTP has no SOCKS support.
    Config socksDoh = defaultConfig();
    socksDoh.upstreams.clear();
    UpstreamConfig doh;
    doh.name = "doh";
    doh.type = "doh";
    doh.address = "https://example.test/dns-query";
    socksDoh.upstreams.push_back(doh);
    socksDoh.defaultTarget = doh.name;
    socksDoh.defaultUpstream = doh.name;
    socksDoh.upstreamProxy.enabled = true;
    socksDoh.upstreamProxy.type = "socks5";
    socksDoh.upstreamProxy.address = "proxy.corp.test";
    socksDoh.upstreamProxy.port = 1080;
    QVERIFY_EXCEPTION_THROWN(validateConfig(socksDoh), std::runtime_error);

    // The same DoH upstream is accepted once the proxy is HTTP.
    socksDoh.upstreamProxy.type = "http";
    validateConfig(socksDoh);
}

void TestConfig::poolsAndRulesRoundTrip() {    Config config = defaultConfig();

    PoolConfig pool;
    pool.name = "fast-pool";
    pool.strategy = "failover";
    pool.servers = {config.upstreams.front().name};
    config.pools.push_back(pool);
    config.defaultTarget = pool.name;
    config.defaultUpstream = pool.name;

    RuleConfig rule;
    rule.name = "block-ads";
    rule.hostnames = {"ads.example.com", "*.doubleclick.net"};
    rule.action = "block";
    rule.blockMode = "null_ip";
    config.rules.push_back(rule);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";
    saveConfig(path, config);

    const Config loaded = loadConfig(path);
    QCOMPARE(loaded.pools.size(), size_t(1));
    QCOMPARE(loaded.pools.front().name, pool.name);
    QCOMPARE(loaded.pools.front().servers, pool.servers);
    QCOMPARE(loaded.rules.size(), size_t(1));
    QCOMPARE(loaded.rules.front().action, rule.action);
    QCOMPARE(loaded.rules.front().blockMode, rule.blockMode);
    QCOMPARE(loaded.rules.front().hostnames, rule.hostnames);
}

void TestConfig::missingFileYieldsDefaults() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "absent.json";
    const Config loaded = loadConfig(path);
    QCOMPARE(loaded.defaultTarget, defaultConfig().defaultTarget);
}

void TestConfig::invalidJsonThrows() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";
    writeFile(path, "{not json");
    QVERIFY_EXCEPTION_THROWN(loadConfig(path), std::runtime_error);
}

void TestConfig::nextDnsTypeIsRejectedEvenWithStamp() {
    Config config;
    UpstreamConfig up;
    up.name = "legacy-nextdns";
    up.type = "nextdns";
    up.stamp = "sdns://AQAAAAAAAAAAAAAAAAAAAAA";  // stamp must not rescue a removed protocol
    config.upstreams.push_back(up);
    config.defaultTarget = up.name;
    config.defaultUpstream = up.name;

    try {
        validateConfig(config);
        QFAIL("validateConfig accepted a nextdns upstream");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("legacy-nextdns") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("NextDNS") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("removed") != std::string::npos, msg.c_str());
    }
}

void TestConfig::nextDnsTypeIsRejectedWhenUnused() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";
    // nextdns is present as an upstream but not the default target and not referenced by rules.
    writeFile(path, R"({
        "default_target": "ok",
        "upstreams": [
            {"name": "ok", "type": "plain", "address": "8.8.8.8"},
            {"name": "unused-nextdns", "type": "nextdns", "address": "https://dns.nextdns.io"}
        ]
    })");
    try {
        loadConfig(path);
        QFAIL("loadConfig accepted an unused nextdns upstream");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("unused-nextdns") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("NextDNS") != std::string::npos, msg.c_str());
    }
}

void TestConfig::legacyNextDnsKeysAreRejectedEvenWhenEmptyOrNull() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";

    const char* variants[] = {
        R"("nextdns_id": "abc", "nextdns_device": "pc")",
        R"("nextdns_id": "", "nextdns_device": "")",
        R"("nextdns_id": null, "nextdns_device": null)",
        R"("nextdns_id": "abc")",
        R"("nextdns_device": "pc")",
    };
    for (const char* legacy : variants) {
        std::string text = R"({"default_target": "ok", "upstreams": [{"name": "ok", "type": "plain", "address": "8.8.8.8", )";
        text += legacy;
        text += R"(}]})";
        writeFile(path, text);
        try {
            loadConfig(path);
            QFAIL("loadConfig accepted legacy nextdns keys");
        } catch (const std::runtime_error& e) {
            const std::string msg = e.what();
            QVERIFY2(msg.find("nextdns") != std::string::npos, msg.c_str());
            QVERIFY2(msg.find("removed") != std::string::npos, msg.c_str());
        }
    }
}

void TestConfig::staleTypeListMentionsOdohAndDoq() {
    Config config;
    UpstreamConfig up;
    up.name = "broken";
    up.type = "bogus";
    config.upstreams.push_back(up);
    config.defaultTarget = up.name;
    config.defaultUpstream = up.name;
    try {
        validateConfig(config);
        QFAIL("validateConfig accepted a bogus type");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("odoh") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("doq") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("nextdns") == std::string::npos, msg.c_str());
    }
}

void TestConfig::exampleConfigHasNoNextDns() {
    const std::string text = readFile(NS9_SOURCE_DIR "/src/config/config.example.json");
    QVERIFY2(text.find("nextdns") == std::string::npos,
             "config.example.json must not advertise the removed NextDNS protocol");
    // The example must still parse and validate.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";
    writeFile(path, text);
    const Config loaded = loadConfig(path);
    validateConfig(loaded);
}

void TestConfig::renameUpdatesAllAliases() {
    Config config;
    UpstreamConfig up;
    up.name = "old-name";
    up.type = "plain";
    up.address = "8.8.8.8";
    config.upstreams.push_back(up);
    config.defaultTarget = "old-name";
    config.defaultUpstream = "old-name";

    PoolConfig pool;
    pool.name = "pool";
    pool.strategy = "failover";
    pool.servers = {"old-name"};
    config.pools.push_back(pool);

    RuleConfig rule;
    rule.name = "r";
    rule.hostnames = {"x.example"};
    rule.action = "process";
    rule.target = "old-name";
    config.rules.push_back(rule);

    renameTargetReferences(config, "old-name", "new-name");

    QCOMPARE(config.defaultTarget, std::string("new-name"));
    QCOMPARE(config.defaultUpstream, std::string("new-name"));
    QCOMPARE(config.pools.front().servers.front(), std::string("new-name"));
    QCOMPARE(config.rules.front().target, std::string("new-name"));
    config.upstreams.front().name = "new-name";
    validateConfig(config);  // the rewritten config must still be valid
}

void TestConfig::renameKeepsUnrelatedReferences() {
    Config config;
    UpstreamConfig a;
    a.name = "a";
    a.type = "plain";
    a.address = "8.8.8.8";
    UpstreamConfig b;
    b.name = "b";
    b.type = "plain";
    b.address = "9.9.9.9";
    config.upstreams = {a, b};
    config.defaultTarget = "b";
    config.defaultUpstream = "b";

    RuleConfig rule;
    rule.name = "r";
    rule.hostnames = {"x.example"};
    rule.action = "process";
    rule.target = "b";
    config.rules.push_back(rule);

    renameTargetReferences(config, "a", "a-renamed");

    QCOMPARE(config.defaultTarget, std::string("b"));
    QCOMPARE(config.rules.front().target, std::string("b"));
}

void TestConfig::interfaceBoundRulesAreRejectedByName() {
    Config config = defaultConfig();
    RuleConfig rule;
    rule.name = "scoped-rule";
    rule.hostnames = {"example.com"};
    rule.interfaceGuid = "{some-guid}";
    config.rules.push_back(rule);

    try {
        validateConfig(config);
        QFAIL("validateConfig accepted an interface-bound rule");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("scoped-rule") != std::string::npos, msg.c_str());
        QVERIFY2(msg.find("interface-bound rules are not supported") != std::string::npos, msg.c_str());
    }

    // An unnamed rule is identified by its pattern.
    Config unnamed = defaultConfig();
    RuleConfig anonymous;
    anonymous.pattern = "*.example.org";
    anonymous.interfaceGuid = "{some-guid}";
    unnamed.rules.push_back(anonymous);
    try {
        validateConfig(unnamed);
        QFAIL("validateConfig accepted an unnamed interface-bound rule");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("*.example.org") != std::string::npos, msg.c_str());
    }
}

void TestConfig::interfaceBoundRulesBlockLoadAndSave() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const std::filesystem::path path = std::filesystem::path(dir.path().toStdString()) / "config.json";

    // Loading a config with an interface binding is rejected.
    writeFile(path, R"({
        "default_target": "ok",
        "upstreams": [{"name": "ok", "type": "plain", "address": "8.8.8.8"}],
        "rules": [{"name": "scoped", "hostnames": ["example.com"], "interface_guid": "{g}"}]
    })");
    try {
        loadConfig(path);
        QFAIL("loadConfig accepted an interface-bound rule");
    } catch (const std::runtime_error& e) {
        const std::string msg = e.what();
        QVERIFY2(msg.find("scoped") != std::string::npos, msg.c_str());
    }

    // Saving is rejected the same way, so the binding cannot persist.
    Config config = defaultConfig();
    RuleConfig rule;
    rule.name = "scoped";
    rule.hostnames = {"example.com"};
    rule.interfaceGuid = "{g}";
    config.rules.push_back(rule);
    QVERIFY_EXCEPTION_THROWN(saveConfig(path, config), std::runtime_error);
}

void TestConfig::generalDnsOptions() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto path = std::filesystem::path(tmp.filePath("config.json").toStdWString());
    const QStringList keys = {"clear_dns_cache_on_change", "intercept_injected_dns",
                              "block_system_dns_tcp", "captive_portal_and_local_bypass"};
    saveConfig(path, defaultConfig());
    auto read = [&] { return QJsonDocument::fromJson(QByteArray::fromStdString(readFile(path))).object(); };
    auto legacy = read();
    for (const auto& k : keys) legacy.remove(k);
    for (int mask = 0; mask < 16; ++mask) {
        auto input = legacy;
        if (mask) for (int i = 0; i < keys.size(); ++i) input[keys[i]] = bool(mask & (1 << i));
        writeFile(path, QJsonDocument(input).toJson().toStdString());
        saveConfig(path, loadConfig(path));
        const auto actual = read();
        for (int i = 0; i < keys.size(); ++i) {
            QVERIFY2(actual.value(keys[i]).isBool(), qPrintable(keys[i]));
            QCOMPARE(actual.value(keys[i]).toBool(), bool(mask & (1 << i)));
        }
    }
    for (const auto& k : keys) {
        auto bad = legacy;
        bad[k] = QStringLiteral("false");
        writeFile(path, QJsonDocument(bad).toJson().toStdString());
        QVERIFY_EXCEPTION_THROWN(loadConfig(path), std::runtime_error);
    }
}

void TestConfig::ednsRoundTripsThroughJson() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = std::filesystem::path(dir.path().toStdWString()) / "config.json";
    Config config = defaultConfig();
    UpstreamConfig& up = config.upstreams.front();
    up.edns.enabled = true;
    up.edns.payloadSize = 1400;
    up.edns.clientSubnet = true;
    up.edns.clientSubnetPrefixV4 = 20;
    up.edns.clientSubnetPrefixV6 = 48;
    up.edns.nsid = true;
    up.edns.cookies = true;
    up.edns.options = {{65001, "cafe"}, {65002, "deadbeef"}};
    saveConfig(path, config);

    const Config loaded = loadConfig(path);
    const EdnsConfig& edns = loaded.upstreams.front().edns;
    QCOMPARE(edns.enabled, true);
    QCOMPARE(edns.payloadSize, uint16_t(1400));
    QCOMPARE(edns.clientSubnet, true);
    QCOMPARE(edns.clientSubnetPrefixV4, 20);
    QCOMPARE(edns.clientSubnetPrefixV6, 48);
    QCOMPARE(edns.nsid, true);
    QCOMPARE(edns.cookies, true);
    QCOMPARE(edns.options.size(), size_t(2));
    QCOMPARE(edns.options[0].code, uint16_t(65001));
    QCOMPARE(edns.options[0].valueHex, std::string("cafe"));
    QCOMPARE(edns.options[1].code, uint16_t(65002));
    QCOMPARE(edns.options[1].valueHex, std::string("deadbeef"));
}

void TestConfig::configsWithoutEdnsLoadWithDefaults() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = std::filesystem::path(dir.path().toStdWString()) / "config.json";
    writeFile(path, R"({
        "listen_port": 5353,
        "upstreams": [{"name": "u", "type": "dot", "address": "192.0.2.1"}],
        "default_target": "u"
    })");
    const Config loaded = loadConfig(path);
    const EdnsConfig& edns = loaded.upstreams.front().edns;
    QCOMPARE(edns.enabled, false);
    QCOMPARE(edns.payloadSize, uint16_t(1232));
    QCOMPARE(edns.clientSubnet, false);
    QCOMPARE(edns.clientSubnetPrefixV4, 24);
    QCOMPARE(edns.clientSubnetPrefixV6, 56);
    QCOMPARE(edns.nsid, false);
    QCOMPARE(edns.cookies, false);
    QVERIFY(edns.options.empty());
}

void TestConfig::saveKeepsUnknownUpstreamData() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto in = std::filesystem::path(dir.path().toStdWString()) / "in.json";
    const auto out = std::filesystem::path(dir.path().toStdWString()) / "out.json";
    writeFile(in, R"({
        "listen_port": 5353,
        "upstreams": [{"name": "u", "type": "dot", "address": "192.0.2.1"}],
        "default_target": "u"
    })");
    saveConfig(out, loadConfig(in));
    const auto saved = QJsonDocument::fromJson(QByteArray::fromStdString(readFile(out))).object();
    const auto upstreams = saved.value("upstreams").toArray();
    QCOMPARE(upstreams.size(), 1);
    QVERIFY(!upstreams.at(0).toObject().contains("edns"));
}

void TestConfig::validateRejectsBadEdns() {
    const auto expectInvalid = [](Config config, const QString& expected) {
        try {
            validateConfig(config);
        } catch (const std::runtime_error& e) {
            QVERIFY2(QString::fromStdString(e.what()).contains(expected), e.what());
            return;
        }
        QFAIL("validateConfig accepted an invalid EDNS configuration");
    };
    const auto base = [] {
        Config config = defaultConfig();
        config.upstreams.front().edns.enabled = true;
        return config;
    };

    Config config = base();
    config.upstreams.front().edns.payloadSize = 511;
    expectInvalid(config, QStringLiteral("edns.payload_size must be between 512 and 4096"));
    config = base();
    config.upstreams.front().edns.payloadSize = 4097;
    expectInvalid(config, QStringLiteral("edns.payload_size must be between 512 and 4096"));
    config = base();
    config.upstreams.front().edns.clientSubnetPrefixV4 = 33;
    expectInvalid(config, QStringLiteral("edns.client_subnet_v4 must be between 0 and 32"));
    config = base();
    config.upstreams.front().edns.clientSubnetPrefixV6 = 129;
    expectInvalid(config, QStringLiteral("edns.client_subnet_v6 must be between 0 and 128"));
    config = base();
    config.upstreams.front().edns.options = {{0, "cafe"}};
    expectInvalid(config, QStringLiteral("edns option code must be between 1 and 65535"));
    config = base();
    config.upstreams.front().edns.options = {{65001, "zz"}};
    expectInvalid(config, QStringLiteral("edns option 65001 value must be even-length hex"));
    config = base();
    config.upstreams.front().edns.options = {{65001, "abc"}};
    expectInvalid(config, QStringLiteral("edns option 65001 value must be even-length hex"));
    config = base();
    config.upstreams.front().edns.options = {{65001, "cafe"}, {65001, "beef"}};
    expectInvalid(config, QStringLiteral("duplicate edns option code 65001"));
    config = base();
    config.upstreams.front().edns.nsid = true;
    config.upstreams.front().edns.options = {{3, "cafe"}};
    expectInvalid(config, QStringLiteral("edns option code 3 conflicts with the NSID/COOKIE/ECS setting"));
    Config doh3 = defaultConfig();
    doh3.upstreams.front().type = "doh3";
    doh3.upstreams.front().address = "192.0.2.1";
    expectInvalid(doh3, QStringLiteral("doh3 requires an https:// URL template"));
    doh3.upstreams.front().address = "https://dns.example/dns query";
    expectInvalid(doh3, QStringLiteral("doh3 requires an https:// URL template"));
    doh3.upstreams.front().address = "https://{dns}.example/dns-query";
    validateConfig(doh3);
}

QTEST_GUILESS_MAIN(TestConfig)
#include "test_config.moc"
