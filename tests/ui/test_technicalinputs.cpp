#include <QtTest/QtTest>

#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QSpinBox>

#include <memory>
#include <vector>

#include "core/config/Config.h"
#include "core/platform/SystemDns.h"
#include "core/net/Upstream.h"
#include "ui/models/ConfigSession.h"
#include "ui/dialogs/RuleDialog.h"
#include "ui/dialogs/ServerDialog.h"
#include "ui/dialogs/WizardDialog.h"

#include <QRadioButton>
#include <QTemporaryDir>
#include <atomic>

static std::atomic<bool> receivedHost{false};
std::unique_ptr<Upstream> Upstream::create(const UpstreamConfig&, const UpstreamProxyConfig&) {
    struct Capture final : Upstream {
        Capture() : Upstream("fake", "plain") {}
        bool exchange(const dns::Bytes& bytes, dns::Bytes&, std::string&) override {
            dns::Query q;
            receivedHost = dns::parseQuery(bytes, q) && q.name == "probe.example";
            return true;
        }
    };
    return std::make_unique<Capture>();
}

namespace {

class ApplicationLayoutDirectionGuard {
public:
    ApplicationLayoutDirectionGuard() : original_(QApplication::layoutDirection()) {}
    ~ApplicationLayoutDirectionGuard() { QApplication::setLayoutDirection(original_); }

    ApplicationLayoutDirectionGuard(const ApplicationLayoutDirectionGuard&) = delete;
    ApplicationLayoutDirectionGuard& operator=(const ApplicationLayoutDirectionGuard&) = delete;

private:
    Qt::LayoutDirection original_;
};

} 

class TestTechnicalInputs : public QObject {
    Q_OBJECT

private slots:
    void technicalFieldsRemainLeftToRightUnderRtl();
    void manualProbeUsesPreference() {
        UpstreamConfig s;
        s.name = "fixture";
        s.type = "plain";
        s.address = "192.0.2.1";
        receivedHost = false;
        ServerDialog dialog(s, nullptr, "probe.example");
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onTestClicked", Qt::DirectConnection));
        QTRY_VERIFY(receivedHost.load());
    }

    void inheritedTarget() {
        RuleConfig r;
        r.isDefaultRule = true;
        r.name = "Renamed";
        r.hostnames = {"*"};
        std::vector<UpstreamConfig> servers(1);
        servers[0].name = "Default";
        std::vector<PoolConfig> pools;
        RuleDialog dlg(r, servers, pools, {});
        auto* target = dlg.findChild<QComboBox*>(QStringLiteral("ruleTarget"));
        QVERIFY(target);
        QCOMPARE(target->currentText(), QStringLiteral("Default"));
        QVERIFY(target->currentData().toString().isEmpty());
        target->setCurrentIndex(target->findData(QStringLiteral("Default")));
        QVERIFY(QMetaObject::invokeMethod(&dlg, "onSaveClicked", Qt::DirectConnection));
        QCOMPARE(r.target, std::string("Default"));
        QVERIFY(r.isDefaultRule);
        RuleDialog again(r, servers, pools, {});
        auto* combo = again.findChild<QComboBox*>(QStringLiteral("ruleTarget"));
        QVERIFY(combo && combo->currentData().toString() == QStringLiteral("Default"));
        combo->setCurrentIndex(0);
        QVERIFY(QMetaObject::invokeMethod(&again, "onSaveClicked", Qt::DirectConnection));
        QVERIFY(r.target.empty() && r.upstream.empty() && r.isDefaultRule);
    }

    void wizardFinishAndCancel() {
        WizardDialog w;
        auto* buttons = w.findChild<QDialogButtonBox*>();
        QVERIFY(buttons);
        QCOMPARE(buttons->button(QDialogButtonBox::Ok)->text(), QStringLiteral("Finish"));
        buttons->button(QDialogButtonBox::Cancel)->click();
        QCOMPARE(w.result(), int(QDialog::Rejected));
        WizardDialog accepted;
        accepted.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(accepted.result(), int(QDialog::Accepted));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = std::filesystem::path(dir.path().toStdWString()) / "config.json";
        ConfigSession session(path);
        QString error;
        QVERIFY(session.needsWizard());
        QVERIFY2(session.finishWizard(accepted.resultConfig(), error), qPrintable(error));
        ConfigSession reopened(path);
        QVERIFY(!reopened.needsWizard());
        QCOMPARE(reopened.saved().defaultTarget, publicDnsPresets().front().name);
        QCOMPARE(reopened.saved().rules.size(), size_t(1));
        QVERIFY(reopened.saved().rules.front().isDefaultRule);

        WizardDialog custom;
        for (auto* option : custom.findChildren<QRadioButton*>()) {
            if (option->text() == QStringLiteral("Manually configure a DNS server")) option->click();
        }
        custom.findChild<QLineEdit*>(QStringLiteral("customUpstreamAddress"))->setText(
            QStringLiteral("https://resolver.example/dns-query"));
        custom.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(custom.result(), int(QDialog::Accepted));
        QVERIFY2(reopened.finishWizard(custom.resultConfig(), error), qPrintable(error));
        const auto saved = loadConfig(path);
        QCOMPARE(saved.defaultTarget, std::string("custom"));
        QCOMPARE(saved.rules.size(), size_t(1));
        QVERIFY(saved.rules.front().target.empty());
    }
};

void TestTechnicalInputs::technicalFieldsRemainLeftToRightUnderRtl() {
    const ApplicationLayoutDirectionGuard restoreDirection;
    QApplication::setLayoutDirection(Qt::RightToLeft);

    UpstreamConfig serverConfig;
    serverConfig.name = "test";
    serverConfig.type = "dot";
    serverConfig.address = "dns.example:853";
    serverConfig.bootstrapIps = {"192.0.2.1", "2001:db8::1"};
    serverConfig.sni = "dns.example";
    serverConfig.proxy = "https://relay.example/odoh";
    ServerDialog server(serverConfig);
    auto* serverProtocol = server.findChild<QComboBox*>(QStringLiteral("serverProtocol"));
    auto* serverPort = server.findChild<QSpinBox*>(QStringLiteral("serverPort"));
    QVERIFY(serverProtocol && serverPort);
    QCOMPARE(serverProtocol->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(serverPort->layoutDirection(), Qt::LeftToRight);
    for (const QString& name : {QStringLiteral("serverAddress"), QStringLiteral("serverBootstrapIps"),
                                QStringLiteral("serverSni"), QStringLiteral("serverProxyUrl")}) {
        auto* field = server.findChild<QLineEdit*>(name);
        QVERIFY2(field, qPrintable(name));
        QCOMPARE(field->layoutDirection(), Qt::LeftToRight);
    }

    WizardDialog wizard;
    auto* customProtocol = wizard.findChild<QComboBox*>(QStringLiteral("customUpstreamProtocol"));
    auto* customAddress = wizard.findChild<QLineEdit*>(QStringLiteral("customUpstreamAddress"));
    QVERIFY(customProtocol && customAddress);
    QCOMPARE(customProtocol->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(customAddress->layoutDirection(), Qt::LeftToRight);

    RuleConfig rule;
    rule.name = "test rule";
    rule.hostnames = {"*.example.com"};
    rule.hostsFile = "C:/dns/hosts.txt";
    rule.localIp = "2001:db8::2";
    const std::vector<UpstreamConfig> upstreams;
    const std::vector<PoolConfig> pools;
    const std::vector<InterfaceInfo> interfaces;
    RuleDialog ruleDialog(rule, upstreams, pools, interfaces);
    auto* hostnames = ruleDialog.findChild<QPlainTextEdit*>(QStringLiteral("ruleHostnames"));
    auto* hostsFile = ruleDialog.findChild<QLineEdit*>(QStringLiteral("ruleHostsFile"));
    auto* localIp = ruleDialog.findChild<QLineEdit*>(QStringLiteral("ruleLocalIp"));
    auto* queryType = ruleDialog.findChild<QComboBox*>(QStringLiteral("queryTypeCombo"));
    QVERIFY(hostnames && hostsFile && localIp && queryType);
    QCOMPARE(hostnames->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(hostsFile->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(localIp->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(queryType->layoutDirection(), Qt::LeftToRight);

}

QTEST_MAIN(TestTechnicalInputs)
#include "test_technicalinputs.moc"
