#include "ui/dialogs/RuleDialog.h"
#include "ui/widgets/FormFields.h"
#include "ui/widgets/HelpButton.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QVBoxLayout>

#include "core/platform/SystemDns.h"

namespace {
constexpr auto kQuickGuideShownSetting = "ruleDialog/quickGuideShown";
}  // namespace

RuleDialog::RuleDialog(RuleConfig& rule,
                       const std::vector<UpstreamConfig>& availableUpstreams,
                       const std::vector<PoolConfig>& availablePools,
                       const std::vector<InterfaceInfo>& interfaces,
                       QWidget* parent)
    : QDialog(parent), rule_(rule), upstreams_(availableUpstreams), pools_(availablePools) {
    setWindowTitle(rule_.name.empty() ? tr("Add Routing Rule") : tr("Edit Routing Rule"));
    resize(640, 610);
    buildUi(interfaces);
    onActionChanged(actionCombo_->currentData().toString());
}

void RuleDialog::buildUi(const std::vector<InterfaceInfo>& interfaces) {
    auto* root = new QVBoxLayout(this);
    if (rule_.name.empty()) {
        QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                           QStringLiteral("9NS"), QStringLiteral("9NS"));
        settings.sync();
        const auto key = QLatin1String(kQuickGuideShownSetting);
        const bool shown = settings.status() == QSettings::NoError && settings.value(key, false).toBool();
        auto* button = new QPushButton(tr("Show quick guide"), this);
        button->setObjectName(QStringLiteral("showQuickGuide"));
        root->addWidget(button, 0, Qt::AlignLeading);

        const auto showGuide = [this, root, button] {
            auto* guide = new QGroupBox(tr("Quick guide"), this);
            guide->setObjectName(QStringLiteral("quickGuide"));
            auto* steps = new QVBoxLayout(guide);
            const QStringList instructions = {
                tr("1. Give the rule a name, such as Block example.com."),
                tr("2. Enter one domain per line without https:// or a page path. Use *.example.com to include example.com and all its subdomains."),
                tr("3. To block a site, choose %1 and keep NXDOMAIN. Leave the other settings unchanged.").arg(tr("Block Query")),
                tr("4. Save the rule, then press Ctrl+S in the main window to save your changes.")
            };
            for (const auto& instruction : instructions) {
                auto* step = new QLabel(instruction, guide);
                step->setWordWrap(true);
                steps->addWidget(step);
            }
            root->insertWidget(0, guide);
            button->hide();
        };
        connect(button, &QPushButton::clicked, this, showGuide);
        if (!shown) {
            showGuide();
            settings.setValue(key, true);
            settings.sync();
        }
    }
    form_ = new QFormLayout();

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setText(QString::fromStdString(rule_.name));

    hostnamesEdit_ = new QPlainTextEdit(this);
    hostnamesEdit_->setObjectName(QStringLiteral("ruleHostnames"));
    hostnamesEdit_->setLayoutDirection(Qt::LeftToRight);
    hostnamesEdit_->setPlaceholderText(tr("Enter domain names or wildcard masks, one per line or separated by semicolon.\n"
                                          "Examples: *.example.com, *.corp.lan, tracker.*, *"));
    QStringList hostList;
    for (const auto& h : rule_.hostnames) {
        hostList << QString::fromStdString(h);
    }
    if (hostList.isEmpty() && !rule_.pattern.empty()) {
        hostList << QString::fromStdString(rule_.pattern);
    }
    hostnamesEdit_->setPlainText(hostList.join(QStringLiteral("\n")));
    hostnamesEdit_->setMaximumHeight(100);

    // Hosts file row
    auto* hostsLayout = new QHBoxLayout();
    hostsFileEdit_ = FormFields::technicalInput(this, QStringLiteral("ruleHostsFile"));
    hostsFileEdit_->setText(QString::fromStdString(rule_.hostsFile));
    hostsFileEdit_->setPlaceholderText(tr("Optional path to /etc/hosts format blocklist"));
    browseHostsBtn_ = new QPushButton(tr("Browse..."), this);
    connect(browseHostsBtn_, &QPushButton::clicked, this, &RuleDialog::onBrowseHostsFile);
    hostsLayout->addWidget(hostsFileEdit_, 1);
    hostsLayout->addWidget(browseHostsBtn_);

    // Action
    actionCombo_ = new QComboBox(this);
    actionCombo_->addItem(tr("Process (Forward to Server/Pool)"), QStringLiteral("process"));
    actionCombo_->addItem(tr("Block Query"), QStringLiteral("block"));
    actionCombo_->addItem(tr("Bypass Proxy (Direct to System DNS)"), QStringLiteral("bypass"));
    actionCombo_->addItem(tr("Local Static IP"), QStringLiteral("local"));

    const std::string initialAction = (rule_.action == "forward") ? "process" : rule_.action;
    FormFields::selectData(actionCombo_, QString::fromStdString(initialAction));

    // Target (Server or Pool)
    targetCombo_ = new QComboBox(this);
    targetCombo_->setObjectName(QStringLiteral("ruleTarget"));
    if (rule_.isDefaultRule) targetCombo_->addItem(tr("Default"), QStringLiteral(""));
    for (const auto& p : pools_) {
        targetCombo_->addItem(tr("[Pool] %1").arg(QString::fromStdString(p.name)), QString::fromStdString(p.name));
    }
    for (const auto& u : upstreams_) {
        targetCombo_->addItem(tr("[Server] %1").arg(QString::fromStdString(u.name)), QString::fromStdString(u.name));
    }
    const std::string initialTarget = !rule_.target.empty() ? rule_.target : rule_.upstream;
    FormFields::selectData(targetCombo_, QString::fromStdString(initialTarget));

    // Block Mode
    blockModeCombo_ = new QComboBox(this);
    blockModeCombo_->addItem(tr("NXDOMAIN (Domain not found)"), QStringLiteral("nxdomain"));
    blockModeCombo_->addItem(tr("Null IP (0.0.0.0 / ::)"), QStringLiteral("null_ip"));
    blockModeCombo_->addItem(tr("REFUSED (Refused error)"), QStringLiteral("refused"));
    blockModeCombo_->addItem(tr("DROP (Silent drop, no response)"), QStringLiteral("drop"));
    FormFields::selectData(blockModeCombo_, QString::fromStdString(rule_.blockMode));

    // Local IP
    localIpEdit_ = FormFields::technicalInput(this, QStringLiteral("ruleLocalIp"));
    localIpEdit_->setText(QString::fromStdString(rule_.localIp));
    localIpEdit_->setPlaceholderText(tr("e.g. 192.168.1.100 or ::1"));

    // Network Interface
    interfaceCombo_ = new QComboBox(this);
    interfaceCombo_->setObjectName(QStringLiteral("interfaceCombo"));
    interfaceCombo_->addItem(tr("Any Active Interface"), QString());
    for (const auto& iface : interfaces) {
        QString label = QString::fromStdString(iface.name);
        if (iface.isVpn) label += tr(" (VPN)");
        interfaceCombo_->addItem(label, QString::fromStdString(iface.guid));
    }
    const auto guid = QString::fromStdString(rule_.interfaceGuid);
    FormFields::selectData(interfaceCombo_, guid, tr("%1 (unavailable, current)").arg(guid));

    // Query Type
    queryTypeCombo_ = new QComboBox(this);
    queryTypeCombo_->setObjectName(QStringLiteral("queryTypeCombo"));
    queryTypeCombo_->setLayoutDirection(Qt::LeftToRight);
    for (const auto& type : QStringList{QStringLiteral("ANY"), QStringLiteral("A"), QStringLiteral("AAAA"),
                                       QStringLiteral("PTR"), QStringLiteral("CNAME"), QStringLiteral("MX"),
                                       QStringLiteral("TXT"), QStringLiteral("SRV")}) {
        queryTypeCombo_->addItem(type, type);
    }
    if (!rule_.queryType.empty()) {
        const QString type = QString::fromStdString(rule_.queryType);
        FormFields::selectData(queryTypeCombo_, type, tr("%1 (current)").arg(type));
    }

    // DNSSEC Policy
    dnssecCombo_ = new QComboBox(this);
    dnssecCombo_->addItem(tr("Default (Inherit global setting)"), QStringLiteral("default"));
    dnssecCombo_->addItem(tr("Force DNSSEC Validation"), QStringLiteral("force"));
    dnssecCombo_->addItem(tr("Ignore / Bypass DNSSEC"), QStringLiteral("ignore"));
    FormFields::selectData(dnssecCombo_, QString::fromStdString(rule_.dnssecMode));

    form_->addRow(tr("Rule Name:"), nameEdit_);
    form_->addRow(tr("Hostname Masks:"), FormFields::withHelp(hostnamesEdit_,
        new HelpButton(hostnamesEdit_->placeholderText(), this)));
    form_->addRow(tr("Hosts / Blocklist File:"), hostsLayout);
    actionHint_ = new HelpButton(QString(), this);
    actionHint_->setObjectName(QStringLiteral("ruleActionHelp"));
    form_->addRow(tr("Action:"), FormFields::withHelp(actionCombo_, actionHint_));
    form_->addRow(tr("Target (Server/Pool):"), targetCombo_);
    form_->addRow(tr("Block Mode:"), blockModeCombo_);
    form_->addRow(tr("Static IP:"), localIpEdit_);
    form_->addRow(tr("Network Interface:"), interfaceCombo_);
    form_->addRow(tr("Query Type:"), queryTypeCombo_);
    form_->addRow(tr("DNSSEC Policy:"), dnssecCombo_);

    root->addLayout(form_);
    root->addStretch();

    connect(actionCombo_, &QComboBox::currentIndexChanged, this, [this] {
        onActionChanged(actionCombo_->currentData().toString());
    });

    root->addWidget(FormFields::saveCancelButtons(this, &RuleDialog::onSaveClicked));
}

void RuleDialog::onActionChanged(const QString& action) {
    form_->setRowVisible(targetCombo_, action == "process");
    form_->setRowVisible(blockModeCombo_, action == "block");
    form_->setRowVisible(localIpEdit_, action == "local");
    if (action == "process") {
        actionHint_->setHelpText(tr("Choose the server or group of servers that will look up these names."));
    } else if (action == "block") {
        actionHint_->setHelpText(tr("NXDOMAIN tells apps that the domain could not be found."));
    } else if (action == "local") {
        actionHint_->setHelpText(tr("Enter the IP address to use for these names, such as your printer’s address."));
    } else {
        actionHint_->setHelpText(tr("Windows will look up these names using your system DNS settings."));
    }
}

void RuleDialog::onBrowseHostsFile() {
    QString path = QFileDialog::getOpenFileName(this, tr("Select Hosts or Blocklist File"),
                                                QString(), tr("Hosts Files (*.txt *hosts*);;All Files (*.*)"));
    if (!path.isEmpty()) {
        hostsFileEdit_->setText(path);
    }
}

void RuleDialog::onSaveClicked() {
    const QString name = nameEdit_->text().trimmed();
    const QString hostnamesText = hostnamesEdit_->toPlainText();
    const QString hostsFile = hostsFileEdit_->text().trimmed();

    QStringList hostList;
    const QStringList lines = hostnamesText.split(QRegularExpression(QStringLiteral("[\r\n;]+")), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QString item = line.trimmed();
        if (!item.isEmpty()) {
            hostList << item;
        }
    }

    if (hostList.isEmpty() && hostsFile.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid Rule"), tr("Please provide at least one hostname mask or select a hosts file."));
        return;
    }

    rule_.name = !name.isEmpty() ? name.toStdString() : (!hostList.isEmpty() ? hostList.front().toStdString() : "Rule");
    rule_.hostnames.clear();
    for (const QString& h : hostList) {
        rule_.hostnames.push_back(h.toStdString());
    }
    rule_.pattern = !rule_.hostnames.empty() ? rule_.hostnames.front() : "";
    rule_.hostsFile = hostsFile.toStdString();
    rule_.action = actionCombo_->currentData().toString().toStdString();
    rule_.target = targetCombo_->currentData().toString().toStdString();
    rule_.upstream = rule_.target;
    rule_.blockMode = blockModeCombo_->currentData().toString().toStdString();
    rule_.localIp = localIpEdit_->text().trimmed().toStdString();
    rule_.interfaceGuid = interfaceCombo_->currentData().toString().toStdString();
    rule_.queryType = queryTypeCombo_->currentData().toString().toStdString();
    rule_.dnssecMode = dnssecCombo_->currentData().toString().toStdString();

    accept();
}
