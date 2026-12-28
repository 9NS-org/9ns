#include <QtTest/QtTest>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include "ui/dialogs/ServerDialog.h"
#include "core/net/Upstream.h"

std::unique_ptr<Upstream> Upstream::create(const UpstreamConfig&, const UpstreamProxyConfig&) {
    return nullptr;
}

class TestServerDialog : public QObject {
    Q_OBJECT

private slots:
    void editPrefillsEveryWidget();
    void ednsGroupFollowsEnableCheckbox();
    void validationStaysInlineAndClearsOnRetry();
};

void TestServerDialog::editPrefillsEveryWidget() {
    UpstreamConfig server;
    server.name = "resolver";
    server.type = "dot";
    server.address = "resolver.example";
    server.port = 8853;
    server.bootstrapIps = {"192.0.2.1", "2001:db8::1"};
    server.sni = "tls.example";
    server.proxy = "https://relay.example/odoh";
    server.tlsVerify = false;
    server.edns.enabled = true;
    server.edns.payloadSize = 1400;
    server.edns.clientSubnet = true;
    server.edns.clientSubnetPrefixV4 = 20;
    server.edns.clientSubnetPrefixV6 = 48;
    server.edns.nsid = true;
    server.edns.cookies = true;
    server.edns.options = {{65001, "cafe"}};

    ServerDialog dialog(server, nullptr, "probe.example");
    auto* type = dialog.findChild<QComboBox*>(QStringLiteral("serverProtocol"));
    auto* address = dialog.findChild<QLineEdit*>(QStringLiteral("serverAddress"));
    auto* port = dialog.findChild<QSpinBox*>(QStringLiteral("serverPort"));
    auto* bootstrap = dialog.findChild<QLineEdit*>(QStringLiteral("serverBootstrapIps"));
    auto* sni = dialog.findChild<QLineEdit*>(QStringLiteral("serverSni"));
    auto* proxy = dialog.findChild<QLineEdit*>(QStringLiteral("serverProxyUrl"));
    auto* ednsEnabled = dialog.findChild<QCheckBox*>(QStringLiteral("serverEdnsEnabled"));
    auto* ednsPayload = dialog.findChild<QSpinBox*>(QStringLiteral("serverEdnsPayload"));
    auto* ednsOptions = dialog.findChild<QLineEdit*>(QStringLiteral("serverEdnsOptions"));
    QVERIFY(type && address && port && bootstrap && sni && proxy);
    QVERIFY(ednsEnabled && ednsPayload && ednsOptions);
    QCOMPARE(type->currentText(), QStringLiteral("dot"));
    QCOMPARE(address->text(), QStringLiteral("resolver.example"));
    QCOMPARE(port->value(), 8853);
    QCOMPARE(bootstrap->text(), QStringLiteral("192.0.2.1, 2001:db8::1"));
    QCOMPARE(sni->text(), QStringLiteral("tls.example"));
    QCOMPARE(proxy->text(), QStringLiteral("https://relay.example/odoh"));
    QCOMPARE(ednsEnabled->isChecked(), true);
    QCOMPARE(ednsPayload->value(), 1400);
    QCOMPARE(ednsOptions->text(), QStringLiteral("65001=cafe"));
}

void TestServerDialog::ednsGroupFollowsEnableCheckbox() {
    UpstreamConfig server;
    server.name = "resolver";
    server.type = "plain";
    server.address = "192.0.2.53";
    server.edns.enabled = false;

    ServerDialog dialog(server, nullptr, "probe.example");
    auto* ednsEnabled = dialog.findChild<QCheckBox*>(QStringLiteral("serverEdnsEnabled"));
    auto* ednsGroup = dialog.findChild<QGroupBox*>(QStringLiteral("serverEdnsGroup"));
    QVERIFY(ednsEnabled && ednsGroup);
    QCOMPARE(ednsEnabled->isChecked(), false);
    QVERIFY(!ednsGroup->isVisibleTo(&dialog));

    ednsEnabled->click();
    QCOMPARE(ednsEnabled->isChecked(), true);
    QVERIFY(ednsGroup->isVisibleTo(&dialog));
    QVERIFY(ednsGroup->isEnabled());

    ednsEnabled->click();
    QCOMPARE(ednsEnabled->isChecked(), false);
    QVERIFY(!ednsGroup->isVisibleTo(&dialog));
}

void TestServerDialog::validationStaysInlineAndClearsOnRetry() {
    UpstreamConfig server;
    server.name = "resolver";
    server.type = "plain";
    server.address = "192.0.2.53";

    ServerDialog dialog(server);
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("serverName"));
    auto* address = dialog.findChild<QLineEdit*>(QStringLiteral("serverAddress"));
    auto* nameError = dialog.findChild<QLabel*>(QStringLiteral("serverNameError"));
    auto* serverError = dialog.findChild<QLabel*>(QStringLiteral("serverValidationError"));
    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    QVERIFY(name && address && nameError && serverError && buttons);
    QPushButton* save = buttons->button(QDialogButtonBox::Save);
    QVERIFY(save);
    QVERIFY(!nameError->isVisibleTo(&dialog));
    QVERIFY(!serverError->isVisibleTo(&dialog));

    name->clear();
    save->click();
    QVERIFY(!QApplication::activeModalWidget());
    QCOMPARE(dialog.result(), 0);
    QVERIFY(nameError->isVisibleTo(&dialog));
    QCOMPARE(nameError->textFormat(), Qt::PlainText);
    QVERIFY(nameError->text().contains(QStringLiteral("name")));
    QVERIFY(!serverError->isVisibleTo(&dialog));

    name->setText(QStringLiteral("resolver"));
    address->clear();
    save->click();
    QVERIFY(!QApplication::activeModalWidget());
    QCOMPARE(dialog.result(), 0);
    QVERIFY(!nameError->isVisibleTo(&dialog));
    QVERIFY(serverError->isVisibleTo(&dialog));
    QCOMPARE(serverError->textFormat(), Qt::PlainText);
    QVERIFY(serverError->text().contains(QStringLiteral("address is required")));

    address->setText(QStringLiteral("192.0.2.53"));
    save->click();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QVERIFY(!nameError->isVisibleTo(&dialog));
    QVERIFY(!serverError->isVisibleTo(&dialog));
    QCOMPARE(server.name, std::string("resolver"));
    QCOMPARE(server.address, std::string("192.0.2.53"));
}

QTEST_MAIN(TestServerDialog)
#include "test_serverdialog.moc"
