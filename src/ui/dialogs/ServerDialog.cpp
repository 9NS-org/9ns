#include "ui/dialogs/ServerDialog.h"
#include "ui/widgets/FormFields.h"
#include "ui/widgets/HelpButton.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>
#include <algorithm>

#include "ui/models/ServerProbe.h"
#include "ui/theme/Theme.h"

namespace {

QString ednsOptionsText(const std::vector<EdnsOptionConfig>& options) {
    QStringList parts;
    for (const EdnsOptionConfig& option : options) {
        parts << QStringLiteral("%1=%2").arg(option.code).arg(QString::fromStdString(option.valueHex));
    }
    return parts.join(QStringLiteral(", "));
}

std::vector<EdnsOptionConfig> parseEdnsOptions(const QString& text) {
    std::vector<EdnsOptionConfig> out;
    for (const QString& part : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        const int eq = trimmed.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        bool ok = false;
        const uint code = trimmed.left(eq).trimmed().toUInt(&ok, 10);
        if (!ok) continue;
        EdnsOptionConfig option;
        option.code = static_cast<uint16_t>(std::min<uint>(code, 65535));
        option.valueHex = trimmed.mid(eq + 1).trimmed().toStdString();
        out.push_back(std::move(option));
    }
    return out;
}

}  // namespace

ServerDialog::ServerDialog(UpstreamConfig& server, QWidget* parent, const std::string& hostname)
    : QDialog(parent), server_(server) {
    setWindowTitle(server_.name.empty() ? tr("Add DNS Server") : tr("Edit DNS Server"));
    resize(480, 420);
    jobs_ = new ResolverJobs(serverProbe(hostname), this);
    connect(jobs_, &ResolverJobs::pingFinished, this, &ServerDialog::onPingFinished);
    buildUi();
    onTypeChanged(typeCombo_->currentText());
}

void ServerDialog::buildUi() {
    auto* root = new QVBoxLayout(this);
    form_ = new QFormLayout();

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setObjectName(QStringLiteral("serverName"));
    nameEdit_->setText(QString::fromStdString(server_.name));
    nameErrorLabel_ = new QLabel(this);
    nameErrorLabel_->setObjectName(QStringLiteral("serverNameError"));
    nameErrorLabel_->setTextFormat(Qt::PlainText);
    nameErrorLabel_->setWordWrap(true);
    nameErrorLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::danger().name()));
    nameErrorLabel_->setVisible(false);

    typeCombo_ = new QComboBox(this);
    typeCombo_->setObjectName(QStringLiteral("serverProtocol"));
    typeCombo_->setLayoutDirection(Qt::LeftToRight);
    typeCombo_->addItems(QStringList{QStringLiteral("doh"), QStringLiteral("doh3"), QStringLiteral("dot"), QStringLiteral("plain"), QStringLiteral("dnscrypt"), QStringLiteral("odoh"), QStringLiteral("doq")});
    typeCombo_->setItemData(typeCombo_->findText(QStringLiteral("doh3")),
                            tr("DNS over HTTPS 3 (HTTP/3)"), Qt::ToolTipRole);
    if (!server_.type.empty()) {
        // Keep types the combo does not list (e.g. "relay") selectable so
        // saving without touching the protocol cannot rewrite them.
        if (typeCombo_->findText(QString::fromStdString(server_.type)) < 0) {
            typeCombo_->addItem(QString::fromStdString(server_.type));
        }
        typeCombo_->setCurrentText(QString::fromStdString(server_.type));
    }

    addressEdit_ = FormFields::technicalInput(this, QStringLiteral("serverAddress"));
    addressEdit_->setText(QString::fromStdString(server_.address));
    serverErrorLabel_ = new QLabel(this);
    serverErrorLabel_->setObjectName(QStringLiteral("serverValidationError"));
    serverErrorLabel_->setTextFormat(Qt::PlainText);
    serverErrorLabel_->setWordWrap(true);
    serverErrorLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::danger().name()));
    serverErrorLabel_->setVisible(false);

    portSpin_ = new QSpinBox(this);
    portSpin_->setObjectName(QStringLiteral("serverPort"));
    portSpin_->setLayoutDirection(Qt::LeftToRight);
    portSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    portSpin_->setRange(0, 65535);
    portSpin_->setSpecialValueText(tr("Default"));
    portSpin_->setValue(server_.port);

    bootstrapEdit_ = FormFields::technicalInput(this, QStringLiteral("serverBootstrapIps"));
    QStringList bootstraps;
    for (const auto& ip : server_.bootstrapIps) {
        bootstraps << QString::fromStdString(ip);
    }
    bootstrapEdit_->setText(bootstraps.join(QStringLiteral(", ")));
    bootstrapEdit_->setPlaceholderText(tr("Comma-separated IP addresses"));

    sniEdit_ = FormFields::technicalInput(this, QStringLiteral("serverSni"));
    sniEdit_->setText(QString::fromStdString(server_.sni));

    proxyEdit_ = FormFields::technicalInput(this, QStringLiteral("serverProxyUrl"));
    proxyEdit_->setText(QString::fromStdString(server_.proxy));
    proxyEdit_->setPlaceholderText(tr("https://relay-host/path (optional ODoH relay)"));

    tlsVerifyCheck_ = new QCheckBox(tr("Verify TLS certificates"), this);
    tlsVerifyCheck_->setChecked(server_.tlsVerify);

    auto* nameRow = new QHBoxLayout();
    nameRow->addWidget(nameEdit_, 1);
    nameRow->addWidget(nameErrorLabel_, 1);
    form_->addRow(tr("Server Name:"), nameRow);
    form_->addRow(tr("Protocol:"), FormFields::withHelp(typeCombo_, new HelpButton(
        QCoreApplication::translate("WizardDialog", "Choose the protocol and enter the matching address or URL from your DNS provider."), this)));
    auto* addressRow = new QHBoxLayout();
    addressRow->addWidget(addressEdit_, 1);
    addressRow->addWidget(serverErrorLabel_, 1);
    form_->addRow(tr("Address / URL:"), addressRow);
    form_->addRow(tr("Port:"), portSpin_);
    form_->addRow(tr("Bootstrap IPs:"), bootstrapEdit_);
    form_->addRow(tr("SNI Hostname:"), sniEdit_);
    form_->addRow(tr("ODoH Relay URL:"), proxyEdit_);
    form_->addRow(tlsVerifyCheck_);
    ednsEnabledCheck_ = new QCheckBox(tr("Enable EDNS options"), this);
    ednsEnabledCheck_->setObjectName(QStringLiteral("serverEdnsEnabled"));
    ednsEnabledCheck_->setChecked(server_.edns.enabled);
    form_->addRow(ednsEnabledCheck_);

    ednsGroup_ = new QGroupBox(tr("Extended DNS (EDNS)"), this);
    auto* ednsForm = new QFormLayout(ednsGroup_);
    ednsPayloadSpin_ = new QSpinBox(ednsGroup_);
    ednsPayloadSpin_->setObjectName(QStringLiteral("serverEdnsPayload"));
    ednsPayloadSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    ednsPayloadSpin_->setRange(512, 4096);
    ednsPayloadSpin_->setValue(server_.edns.payloadSize);
    ednsForm->addRow(tr("UDP payload size:"), FormFields::withHelp(ednsPayloadSpin_, new HelpButton(
        tr("EDNS adds options to DNS queries. Client subnet (ECS) shares part of your IP address with the resolver."), ednsGroup_)));
    ednsClientSubnetCheck_ = new QCheckBox(tr("Client subnet (ECS)"), ednsGroup_);
    ednsClientSubnetCheck_->setObjectName(QStringLiteral("serverEdnsClientSubnet"));
    ednsClientSubnetCheck_->setChecked(server_.edns.clientSubnet);
    ednsForm->addRow(ednsClientSubnetCheck_);
    ednsPrefixV4Spin_ = new QSpinBox(ednsGroup_);
    ednsPrefixV4Spin_->setObjectName(QStringLiteral("serverEdnsPrefixV4"));
    ednsPrefixV4Spin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    ednsPrefixV4Spin_->setRange(0, 32);
    ednsPrefixV4Spin_->setValue(server_.edns.clientSubnetPrefixV4);
    ednsForm->addRow(tr("IPv4 prefix length:"), ednsPrefixV4Spin_);
    ednsPrefixV6Spin_ = new QSpinBox(ednsGroup_);
    ednsPrefixV6Spin_->setObjectName(QStringLiteral("serverEdnsPrefixV6"));
    ednsPrefixV6Spin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    ednsPrefixV6Spin_->setRange(0, 128);
    ednsPrefixV6Spin_->setValue(server_.edns.clientSubnetPrefixV6);
    ednsForm->addRow(tr("IPv6 prefix length:"), ednsPrefixV6Spin_);
    ednsNsidCheck_ = new QCheckBox(tr("NSID (server identity)"), ednsGroup_);
    ednsNsidCheck_->setObjectName(QStringLiteral("serverEdnsNsid"));
    ednsNsidCheck_->setChecked(server_.edns.nsid);
    ednsForm->addRow(ednsNsidCheck_);
    ednsCookiesCheck_ = new QCheckBox(tr("DNS cookies"), ednsGroup_);
    ednsCookiesCheck_->setObjectName(QStringLiteral("serverEdnsCookies"));
    ednsCookiesCheck_->setChecked(server_.edns.cookies);
    ednsForm->addRow(ednsCookiesCheck_);
    ednsOptionsEdit_ = FormFields::technicalInput(ednsGroup_, QStringLiteral("serverEdnsOptions"));
    ednsOptionsEdit_->setPlaceholderText(tr("code=hex, e.g. 65001=cafe"));
    ednsOptionsEdit_->setText(ednsOptionsText(server_.edns.options));
    ednsForm->addRow(tr("Custom options:"), ednsOptionsEdit_);
    ednsGroup_->setObjectName(QStringLiteral("serverEdnsGroup"));

    const auto updateEdnsEnabled = [this](bool on) {
        ednsGroup_->setVisible(on);
        ednsGroup_->setEnabled(on);
        ednsPrefixV4Spin_->setEnabled(on && ednsClientSubnetCheck_->isChecked());
        ednsPrefixV6Spin_->setEnabled(on && ednsClientSubnetCheck_->isChecked());
    };
    updateEdnsEnabled(ednsEnabledCheck_->isChecked());
    connect(ednsEnabledCheck_, &QCheckBox::toggled, this, updateEdnsEnabled);
    connect(ednsClientSubnetCheck_, &QCheckBox::toggled, this, [this, updateEdnsEnabled] {
        updateEdnsEnabled(ednsEnabledCheck_->isChecked());
    });

    root->addLayout(form_);
    root->addWidget(ednsGroup_);

    // Test Box
    auto* testBox = new QGroupBox(tr("Reachability & Health Check"), this);
    auto* testLayout = new QHBoxLayout(testBox);
    testButton_ = new QPushButton(tr("Test Server"), testBox);
    testResultLabel_ = new QLabel(testBox);
    testLayout->addWidget(testButton_);
    testLayout->addWidget(testResultLabel_, 1);
    testLayout->addWidget(new HelpButton(tr("Click 'Test Server' to check response time."), testBox));
    root->addWidget(testBox);

    root->addWidget(FormFields::saveCancelButtons(this, &ServerDialog::onSaveClicked));

    connect(typeCombo_, &QComboBox::currentTextChanged, this, &ServerDialog::onTypeChanged);
    connect(testButton_, &QPushButton::clicked, this, &ServerDialog::onTestClicked);
}

void ServerDialog::onTypeChanged(const QString& type) {
    const bool isTls = (type == "doh" || type == "doh3" || type == "dot" || type == "odoh" || type == "doq");
    const bool isDot = (type == "dot");
    const bool isDoq = (type == "doq");
    const bool isOdoh = (type == "odoh");

    // Only the rows the protocol uses are shown; the rest are hidden instead
    // of sitting there disabled.
    form_->setRowVisible(bootstrapEdit_, isTls);
    form_->setRowVisible(sniEdit_, isDot || isDoq);
    form_->setRowVisible(proxyEdit_, isOdoh);
    form_->setRowVisible(tlsVerifyCheck_, isTls);
    addressEdit_->setPlaceholderText(type == "doh3" ? tr("https://host/{dns}") : QString());
}

ServerFields ServerDialog::fieldsFromWidgets() const {
    ServerFields fields;
    fields.name = nameEdit_->text().trimmed().toStdString();
    fields.type = typeCombo_->currentText().toStdString();
    fields.address = addressEdit_->text().trimmed().toStdString();
    fields.port = static_cast<uint16_t>(portSpin_->value());
    fields.sni = sniEdit_->text().trimmed().toStdString();
    fields.proxy = proxyEdit_->text().trimmed().toStdString();
    fields.tlsVerify = tlsVerifyCheck_->isChecked();
    const QStringList ips = bootstrapEdit_->text().split(',', Qt::SkipEmptyParts);
    for (const QString& ip : ips) {
        fields.bootstrapIps.push_back(ip.trimmed().toStdString());
    }
    fields.edns.enabled = ednsEnabledCheck_->isChecked();
    fields.edns.payloadSize = static_cast<uint16_t>(ednsPayloadSpin_->value());
    fields.edns.clientSubnet = ednsClientSubnetCheck_->isChecked();
    fields.edns.clientSubnetPrefixV4 = ednsPrefixV4Spin_->value();
    fields.edns.clientSubnetPrefixV6 = ednsPrefixV6Spin_->value();
    fields.edns.nsid = ednsNsidCheck_->isChecked();
    fields.edns.cookies = ednsCookiesCheck_->isChecked();
    fields.edns.options = parseEdnsOptions(ednsOptionsEdit_->text());
    return fields;
}

void ServerDialog::onTestClicked() {
    if (testInFlight_) {
        return;
    }
    // The probe config is exactly what Save would store, so the test result
    // describes the config the user is about to commit.
    const UpstreamConfig config = upstreamFromServerFields(server_, fieldsFromWidgets());

    ++testGeneration_;
    testInFlight_ = true;
    testButton_->setEnabled(false);
    testResultLabel_->setStyleSheet(QString());
    testResultLabel_->setText(tr("Pinging server..."));
    jobs_->startPing(config, testGeneration_);
}

void ServerDialog::onPingFinished(const PingResult& result) {
    if (result.generation != testGeneration_ || !testInFlight_) {
        return;
    }
    testInFlight_ = false;
    testButton_->setEnabled(true);
    if (result.ok) {
        testResultLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;").arg(Theme::success().name()));
        testResultLabel_->setText(tr("Operational - Latency: %1 ms").arg(result.rttMs));
    } else {
        testResultLabel_->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;").arg(Theme::danger().name()));
        testResultLabel_->setText(tr("Failed: ") + result.error);
    }
}

void ServerDialog::onSaveClicked() {
    nameErrorLabel_->clear();
    nameErrorLabel_->setVisible(false);
    serverErrorLabel_->clear();
    serverErrorLabel_->setVisible(false);
    const ServerFields fields = fieldsFromWidgets();
    if (fields.name.empty()) {
        nameErrorLabel_->setText(tr("Please provide a name for this upstream."));
        nameErrorLabel_->setVisible(true);
        nameEdit_->setFocus();
        return;
    }
    try {
        Config probe;
        probe.upstreams = {upstreamFromServerFields(server_, fields)};
        probe.defaultTarget = probe.upstreams.front().name;
        validateConfig(probe);
    } catch (const std::exception& e) {
        serverErrorLabel_->setText(QString::fromUtf8(e.what()));
        serverErrorLabel_->setVisible(true);
        addressEdit_->setFocus();
        return;
    }
    server_ = upstreamFromServerFields(server_, fields);
    accept();
}

void ServerDialog::done(int result) {
    // Drop queued probes and invalidate in-flight results before teardown.
    ++testGeneration_;
    testInFlight_ = false;
    jobs_->cancelAll();
    QDialog::done(result);
}
