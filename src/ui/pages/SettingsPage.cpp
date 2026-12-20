#include "ui/pages/SettingsPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include "ui/widgets/FormFields.h"
#include "ui/theme/Localization.h"
#include "ui/models/QueryLogSettings.h"
#include "ui/theme/Theme.h"

namespace {

QVBoxLayout* addTab(QTabWidget* tabs, const QString& title) {
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* body = new QWidget;
    body->setObjectName(QStringLiteral("settingsBody"));
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(8, 12, 8, 8);
    layout->setSpacing(12);
    layout->setAlignment(Qt::AlignTop);
    scroll->setWidget(body);
    tabs->addTab(scroll, title);
    return layout;
}

QVBoxLayout* section(QVBoxLayout* parent, const QString& title, const QString& icon) {
    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("settingsCard"));
    card->setAccessibleName(title);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 14, 18, 16);
    layout->setSpacing(12);
    auto* heading = new QHBoxLayout;
    const QIcon image(QStringLiteral(":/icons/%1.svg").arg(icon));
    if (!image.isNull()) {
        auto* symbol = new QLabel(card);
        symbol->setPixmap(image.pixmap(18, 18));
        heading->addWidget(symbol);
    }
    auto* label = new QLabel(title, card);
    label->setObjectName(QStringLiteral("settingsHeading"));
    label->setFont(Theme::titleFont());
    label->setWordWrap(true);
    heading->addWidget(label, 1);
    layout->addLayout(heading);
    parent->addWidget(card);
    return layout;
}

QFormLayout* form(QVBoxLayout* section, QCheckBox* toggle = nullptr) {
    auto* layout = new QFormLayout;
    layout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->setHorizontalSpacing(20);
    layout->setVerticalSpacing(10);
    if (toggle) {
        auto* fields = new QWidget;
        fields->setLayout(layout);
        layout->setContentsMargins(0, 0, 0, 0);
        section->addWidget(fields);
        const auto updateFields = [fields](bool enabled) {
            fields->setEnabled(enabled);
            fields->setVisible(enabled);
        };
        QObject::connect(toggle, &QCheckBox::toggled, fields, updateFields);
        updateFields(toggle->isChecked());
    } else {
        section->addLayout(layout);
    }
    return layout;
}

QSpinBox* numberField(QWidget* parent, int minimum, int maximum, const QString& name = {}) {
    auto* field = new QSpinBox(parent);
    field->setObjectName(name);
    field->setRange(minimum, maximum);
    field->setButtonSymbols(QAbstractSpinBox::NoButtons);
    field->setMaximumWidth(160);
    return field;
}

int defaultProxyPort(const QString& type) {
    return type == QStringLiteral("http") ? 8080 : 1080;
}

QLabel* hint(const QString& text) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setProperty("hint", true);
    return label;
}
QCheckBox* optionRow(QVBoxLayout* parent, const QString& name, const QString& title,
                     const QString& detail, const QString& tip, QWidget* card) {
    auto* box = new QCheckBox(title, card);
    box->setObjectName(name);
    box->setToolTip(tip);
    parent->addWidget(box);
    if (!detail.isEmpty()) {
        auto* note = hint(detail);
        note->setContentsMargins(24, 0, 0, 0);
        parent->addWidget(note);
    }
    return box;
}

}  // namespace

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* tabs = new QTabWidget(this);
    tabs->setDocumentMode(true);
    tabs->setUsesScrollButtons(true);
    tabs->setElideMode(Qt::ElideNone);
    tabs->tabBar()->setExpanding(false);
    outer->addWidget(tabs, 1);
    auto* general = addTab(tabs, tr("General"));
    auto* dns = addTab(tabs, tr("DNS"));
    auto* proxies = addTab(tabs, tr("Proxies"));
    auto* service = addTab(tabs, tr("Windows Service"));
    if (!Theme::isHighContrast()) {
        setStyleSheet(QStringLiteral(R"(
            QWidget#settingsBody, QScrollArea { background: #f8fafc; }
            QTabBar::tab { padding: 10px 14px; color: #475569; border-bottom: 3px solid #e2e8f0; }
            QTabBar::tab:hover { background: #f0fdfa; }
            QTabBar::tab:selected { color: #0f766e; background: #f0fdfa; border-color: #0d9488; }
            QTabBar::tab:selected:focus { background: #ccfbf1; }
            QFrame#settingsCard { background: white; border: 1px solid #dce4ed; border-radius: 10px; }
            QLabel { color: #334155; }
            QLabel#settingsHeading { color: #0f172a; font-size: 15px; font-weight: bold; }
            QLabel[hint="true"] { color: #526379; }
            QCheckBox::indicator:checked { image: url(:/icons/resolver-checked.svg); }
            QCheckBox:disabled { color: #64748b; }
            QPushButton { padding: 6px 8px; }
            QPushButton:focus { border-color: #0d9488; }
            QPushButton#saveSettings { background: #0f766e; border-color: #0f766e; color: white; font-weight: bold; }
            QPushButton#saveSettings:hover { background: #115e59; }
            QPushButton#saveSettings:pressed, QPushButton#saveSettings:focus { border-color: #042f2e; background: #134e4a; }
        )"));
    }

    buildGeneralTab(general);
    buildDnsTab(dns);
    buildInboundProxy(proxies);
    buildOutboundProxy(proxies);
    buildServiceTab(service);

    auto* actions = new QHBoxLayout();
    actions->setContentsMargins(4, 4, 4, 4);
    actions->setSpacing(4);
    auto* saveBtn = actionButton(tr("Save Changes"), &SettingsPage::saveRequested);
    saveBtn->setObjectName(QStringLiteral("saveSettings"));
    saveBtn->setDefault(true);
    actions->addWidget(actionButton(tr("Open Data Folder"), &SettingsPage::openDataFolderRequested));
    actions->addStretch(1);
    actions->addWidget(actionButton(tr("Reload from Disk"), &SettingsPage::reloadRequested));
    actions->addWidget(saveBtn);
    outer->addLayout(actions);
}

QPushButton* SettingsPage::actionButton(const QString& text, void (SettingsPage::*request)()) {
    auto* button = new QPushButton(text);
    connect(button, &QPushButton::clicked, this, request);
    return button;
}

void SettingsPage::buildGeneralTab(QVBoxLayout* general) {
    auto* languageLayout = section(general, tr("Language"), QStringLiteral("globe"));
    auto* languageBox = languageLayout->parentWidget();
    auto* languageForm = form(languageLayout);
    languageCombo_ = new QComboBox(languageBox);
    languageCombo_->setObjectName(QStringLiteral("languageSelector"));
    languageCombo_->setMaximumWidth(320);
    for (const auto& language : Localization::languages()) {
        languageCombo_->addItem(language.second, language.first);
    }
    FormFields::selectData(languageCombo_, Localization::preferredLanguage());
    languageForm->addRow(tr("&Language:"), languageCombo_);
    languageInfo_ = hint(tr("Language changes take effect after restarting 9NS."));
    languageInfo_->setObjectName(QStringLiteral("languageRestartInfo"));
    languageForm->addRow(languageInfo_);
    connect(languageCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        const QString code = languageCombo_->itemData(index).toString();
        if (code == Localization::preferredLanguage()) return;
        languageInfo_->setText(Localization::setPreferredLanguage(code)
            ? tr("Restart 9NS to apply the selected language.")
            : tr("The language preference could not be saved."));
    });

    auto* appLayout = section(general, tr("Application & Background Operation"), QStringLiteral("settings"));
    auto* appBox = appLayout->parentWidget();
    autostartCheck_ = new QCheckBox(tr("Start 9NS when I sign in"), appBox);
    closeToTrayCheck_ = new QCheckBox(tr("Closing the window keeps 9NS in the tray"), appBox);
    appLayout->addWidget(autostartCheck_);
    appLayout->addWidget(closeToTrayCheck_);

    auto* logLayout = section(general, tr("Logging"), QStringLiteral("query-log"));
    auto* logBox = logLayout->parentWidget();
    auto* logForm = form(logLayout);
    logLevelCombo_ = new QComboBox(logBox);
    logLevelCombo_->setMaximumWidth(320);
    logLevelCombo_->addItems({QStringLiteral("error"), QStringLiteral("info"), QStringLiteral("debug")});
    logForm->addRow(tr("Log &level:"), logLevelCombo_);
    logFileEdit_ = FormFields::technicalInput(logBox, QStringLiteral("logFile"));
    logFileEdit_->setToolTip(tr("Log file name inside the data folder (empty disables the log file)"));
    logForm->addRow(tr("Log &file:"), logFileEdit_);
    logLayout->addWidget(hint(logFileEdit_->toolTip()));
    auto* queryLogLayout = section(general, tr("Query Log"), QStringLiteral("query-log"));
    auto* queryLogBox = queryLogLayout->parentWidget();
    auto* queryLogForm = form(queryLogLayout);
    queryLogCheck_ = new QCheckBox(tr("Show query log"), queryLogBox);
    queryLogCheck_->setAccessibleName(tr("Show query log"));
    queryLogForm->addRow(queryLogCheck_);
    queryLogFilterCombo_ = new QComboBox(queryLogBox);
    queryLogFilterCombo_->setAccessibleName(tr("Default status filter"));
    queryLogFilterCombo_->addItem(tr("All"), QString());
    queryLogFilterCombo_->addItem(tr("Resolved"), QStringLiteral("Resolved"));
    queryLogFilterCombo_->addItem(tr("Cached"), QStringLiteral("Cached"));
    queryLogFilterCombo_->addItem(tr("Blocked"), QStringLiteral("Blocked"));
    queryLogFilterCombo_->addItem(tr("Local"), QStringLiteral("Local"));
    queryLogFilterCombo_->addItem(tr("Error"), QStringLiteral("Error"));
    queryLogFilterCombo_->addItem(tr("Bogus"), QStringLiteral("Bogus"));
    queryLogForm->addRow(tr("Default status &filter:"), queryLogFilterCombo_);
    const auto persistQueryLog = [this] {
        QueryLogSettings settings;
        settings.enabled = queryLogCheck_->isChecked();
        settings.statusFilter = queryLogFilterCombo_->currentData().toString();
        saveQueryLogSettings(settings);
    };
    connect(queryLogCheck_, &QCheckBox::toggled, this, [this, persistQueryLog](bool on) {
        persistQueryLog();
        emit queryLogDisplayChanged(on);
    });
    connect(queryLogFilterCombo_, &QComboBox::currentIndexChanged, this, persistQueryLog);
}

void SettingsPage::buildDnsTab(QVBoxLayout* dns) {
    auto* listenerLayout = section(dns, tr("Listener & Cache"), QStringLiteral("servers"));
    auto* listenerBox = listenerLayout->parentWidget();
    auto* listenerForm = form(listenerLayout);
    portSpin_ = numberField(listenerBox, 1, 65535, QStringLiteral("listenPort"));
    portSpin_->setToolTip(tr("UDP/TCP port 9NS listens on. Use 53 when 9NS is the system DNS."));
    listenerForm->addRow(tr("Listen &port:"), portSpin_);
    cacheSpin_ = numberField(listenerBox, 0, 1000000, QStringLiteral("cacheEntries"));
    cacheSpin_->setToolTip(tr("Maximum cached replies. 0 turns the reply cache off."));
    listenerForm->addRow(tr("&Cache entries:"), cacheSpin_);
    auto* ttlTitle = hint(tr("Reply TTL"));
    ttlTitle->setStyleSheet(QStringLiteral("font-weight: 600; color: #0f172a; margin-top: 4px;"));
    listenerLayout->addWidget(ttlTitle);
    auto* ttlForm = form(listenerLayout);
    minTtlSpin_ = numberField(listenerBox, 0, 86400, QStringLiteral("minTtl"));
    minTtlSpin_->setToolTip(tr("Minimum TTL applied to upstream replies. 0 keeps the upstream TTL."));
    minTtlSpin_->setSuffix(tr(" s"));
    ttlForm->addRow(tr("Minimum:"), minTtlSpin_);
    maxTtlSpin_ = numberField(listenerBox, 0, 86400, QStringLiteral("maxTtl"));
    maxTtlSpin_->setToolTip(tr("Upper bound for upstream reply TTLs."));
    maxTtlSpin_->setSuffix(tr(" s"));
    ttlForm->addRow(tr("Maximum:"), maxTtlSpin_);
    negativeTtlSpin_ = numberField(listenerBox, 0, 86400, QStringLiteral("negativeTtl"));
    negativeTtlSpin_->setToolTip(tr("TTL used for negative (NXDOMAIN) replies."));
    negativeTtlSpin_->setSuffix(tr(" s"));
    ttlForm->addRow(tr("Negative:"), negativeTtlSpin_);
    listenerLayout->addWidget(hint(tr("TTLs apply to replies served from cache and to freshly resolved answers.")));
    auto* systemLayout = section(dns, tr("System Integration"), QStringLiteral("dashboard"));
    auto* systemBox = systemLayout->parentWidget();
    systemDnsCheck_ = new QCheckBox(tr("Set 9NS as the Windows system DNS"), systemBox);
    systemDnsCheck_->setObjectName(QStringLiteral("systemDns"));
    systemDnsCheck_->setToolTip(
        tr("Points active network adapters at 127.0.0.1 (and optionally ::1). Needs administrator rights and listen port 53."));
    systemLayout->addWidget(systemDnsCheck_);
    ipv6Check_ = new QCheckBox(tr("Also redirect IPv6 loopback (::1)"), systemBox);
    ipv6Check_->setObjectName(QStringLiteral("ipv6Loopback"));
    ipv6Check_->setToolTip(tr("Advertise 127.0.0.1 and ::1 on adapters. Leave on for full dual-stack coverage."));
    systemLayout->addWidget(ipv6Check_);
    leakPreventCheck_ = new QCheckBox(tr("Prevent DNS leaks (disable Smart Multi-Homed Resolution)"), systemBox);
    leakPreventCheck_->setObjectName(QStringLiteral("preventDnsLeaks"));
    leakPreventCheck_->setToolTip(
        tr("Blocks Windows from sending queries to every adapter at once. Keep enabled when 9NS is the system DNS."));
    systemLayout->addWidget(leakPreventCheck_);
    systemLayout->addWidget(hint(tr("System DNS changes apply when the engine starts. Stop the engine to restore adapter settings.")));
    auto* policyLayout = section(dns, tr("DNS Protection"), QStringLiteral("rules"));
    auto* policyBox = policyLayout->parentWidget();
    clearOnChange_ = optionRow(policyLayout, QStringLiteral("clearDnsCacheOnChange"),
                               tr("Clear DNS cache when the configuration is saved"),
                               tr("Flushes 9NS and the Windows resolver cache after Save Changes."),
                               tr("Runs on saved changes only. Useful after editing rules or upstreams."),
                               policyBox);
    injectedDns_ = optionRow(policyLayout, QStringLiteral("interceptInjectedDns"),
                             tr("Intercept DNS packets injected by third-party filters"),
                             tr("Forces UDP port 53 through 9NS. Requires the NineNsFlt kernel DNS guard."),
                             tr("Covers UDP port 53. Needs administrator rights and the optional DNS guard driver."),
                             policyBox);
    blockResolverTcp_ = optionRow(policyLayout, QStringLiteral("blockSystemDnsTcp"),
                                  tr("Block plain DNS over TCP from the system resolver"),
                                  tr("Blocks TCP port 53 to remote resolvers. Loopback stays allowed."),
                                  tr("Excludes loopback so 9NS keeps working. Requires the NineNsFlt DNS guard."),
                                  policyBox);
    portalAndLocal_ = optionRow(policyLayout, QStringLiteral("captivePortalAndLocalBypass"),
                                tr("Detect captive portals and bypass local DNS"),
                                tr("Local names and portal sign-in traffic use the adapter DNS directly."),
                                tr("During portal sign-in, queries may go unencrypted to the network DNS for up to five minutes."),
                                policyBox);
    auto* checksLayout = section(dns, tr("Validation & Diagnostics"), QStringLiteral("query-log"));
    auto* checksBox = checksLayout->parentWidget();
    dnssecCheck_ = new QCheckBox(tr("DNSSEC validation (trust AD from authenticated resolvers)"), checksBox);
    dnssecCheck_->setObjectName(QStringLiteral("dnssecValidation"));
    dnssecCheck_->setToolTip(
        tr("Marks replies Secure, Insecure, Bogus, or Indeterminate. Bogus answers are returned as SERVFAIL."));
    checksLayout->addWidget(dnssecCheck_);
    auto* checksForm = form(checksLayout);
    testHostname_ = FormFields::technicalInput(checksBox, QStringLiteral("testHostname"));
    testHostname_->setToolTip(tr("Hostname used by server latency tests. Use a public name without a trailing dot."));
    concurrentChecks_ = numberField(checksBox, 1, Config::maxConcurrentChecks,
                                    QStringLiteral("concurrentServerChecks"));
    concurrentChecks_->setToolTip(tr("How many browser latency checks run at once. Extra checks queue."));
    checksForm->addRow(tr("Test hostname:"), testHostname_);
    checksForm->addRow(tr("Concurrent server checks:"), concurrentChecks_);
    checksLayout->addWidget(hint(tr("Save settings before running server tests so these values are in effect.")));
}

void SettingsPage::buildInboundProxy(QVBoxLayout* proxies) {
    auto* forwardLayout = section(proxies, tr("Inbound Proxy (local applications → destinations)"), QStringLiteral("dashboard"));
    auto* forwardBox = forwardLayout->parentWidget();
    forwardBox->setToolTip(tr("Accepts local application connections on loopback only. Save and restart the engine to apply changes."));
    forwardProxyCheck_ = new QCheckBox(tr("Enable local SOCKS / HTTP proxy"), forwardBox);
    forwardProxyCheck_->setObjectName(QStringLiteral("forwardProxyEnabled"));
    forwardLayout->addWidget(forwardProxyCheck_);
    forwardLayout->addWidget(hint(forwardBox->toolTip()));
    auto* forwardForm = form(forwardLayout, forwardProxyCheck_);
    forwardProxyPort_ = numberField(forwardBox, 1, 65535, QStringLiteral("forwardProxyPort"));
    forwardForm->addRow(tr("Proxy port:"), forwardProxyPort_);
    forwardProxyUsername_ = FormFields::technicalInput(forwardBox, QStringLiteral("forwardProxyUsername"));
    forwardProxyUsername_->setToolTip(tr("Optional authentication: set both username and password. SOCKS4 is unavailable when authentication is enabled."));
    forwardForm->addRow(tr("Username:"), forwardProxyUsername_);
    forwardProxyPassword_ = FormFields::technicalInput(forwardBox, QStringLiteral("forwardProxyPassword"), QLineEdit::Password);
    forwardProxyPassword_->setToolTip(tr("Credentials are stored in the protected configuration file, not encrypted. Authentication is for local applications only."));
    forwardForm->addRow(tr("Password:"), forwardProxyPassword_);
    forwardProxyMaxClients_ = numberField(forwardBox, 1, 1024, QStringLiteral("forwardProxyMaxClients"));
    forwardProxyMaxClients_->setToolTip(tr("Concurrent client connections"));
    forwardForm->addRow(tr("Maximum clients:"), forwardProxyMaxClients_);
    forwardProxyIdleTimeout_ = numberField(forwardBox, 5, 3600, QStringLiteral("forwardProxyIdleTimeout"));
    forwardProxyIdleTimeout_->setSuffix(tr(" s"));
    forwardProxyIdleTimeout_->setToolTip(tr("Close a tunnel after this much silence"));
    forwardForm->addRow(tr("Idle timeout:"), forwardProxyIdleTimeout_);
    forwardProxyAllowPlainHttp_ = new QCheckBox(tr("Also forward plain HTTP requests"), forwardBox);
    forwardProxyAllowPlainHttp_->setObjectName(QStringLiteral("forwardProxyAllowPlainHttp"));
    forwardProxyAllowPlainHttp_->setToolTip(
        tr("Unchecked: only CONNECT and SOCKS tunnels are accepted; plain requests get 405"));
    forwardForm->addRow(forwardProxyAllowPlainHttp_);
    forwardProxyInfo_ = new QLabel(
        tr("The listener is loopback-only; loopback and unspecified destinations are refused. "
           "SOCKS5, SOCKS4a and HTTP CONNECT "
           "share this port. TCP CONNECT only—no SOCKS BIND or UDP ASSOCIATE. Use SOCKS5h or SOCKS4a "
           "to send hostnames through 9NS for DNS rules and logging. Optional authentication requires "
           "both username and password and disables SOCKS4/4a. SOCKS5 username/password and HTTP "
           "Basic authentication are not encrypted on the local connection. Plain HTTP forwarding "
           "is optional and unencrypted."), forwardBox);
    forwardProxyInfo_->setObjectName(QStringLiteral("forwardProxyInfo"));
    forwardProxyInfo_->setWordWrap(true);
    forwardProxyInfo_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    forwardForm->addRow(forwardProxyInfo_);
}

void SettingsPage::buildOutboundProxy(QVBoxLayout* proxies) {
    auto* upstreamLayout = section(proxies, tr("Outbound DNS Proxy (9NS → DNS servers)"), QStringLiteral("globe"));
    auto* upstreamBox = upstreamLayout->parentWidget();
    upstreamBox->setToolTip(tr("Send supported DNS queries through a corporate SOCKS5 or HTTP proxy. "
                               "Queries fail rather than falling back to direct connections; resolution "
                               "of the proxy's own hostname occurs outside the tunnel. "
                               "Save and restart the engine to apply changes."));
    upstreamProxyCheck_ = new QCheckBox(tr("Route supported DNS transports through this proxy"), upstreamBox);
    upstreamProxyCheck_->setObjectName(QStringLiteral("upstreamProxyEnabled"));
    upstreamLayout->addWidget(upstreamProxyCheck_);
    upstreamLayout->addWidget(hint(upstreamBox->toolTip()));
    auto* upstreamForm = form(upstreamLayout, upstreamProxyCheck_);
    upstreamProxyType_ = new QComboBox(upstreamBox);
    upstreamProxyType_->setObjectName(QStringLiteral("upstreamProxyType"));
    upstreamProxyType_->setEditable(false);
    upstreamProxyType_->addItems({QStringLiteral("socks5"), QStringLiteral("http")});
    upstreamProxyType_->setToolTip(tr("DoH and ODoH require HTTP. SOCKS5 supports TCP-based DNS transports only."));
    upstreamForm->addRow(tr("&Type:"), upstreamProxyType_);
    upstreamProxyAddress_ = FormFields::technicalInput(upstreamBox, QStringLiteral("upstreamProxyAddress"));
    upstreamProxyAddress_->setPlaceholderText(tr("proxy.corp.example or 10.0.0.1"));
    upstreamForm->addRow(tr("&Address:"), upstreamProxyAddress_);
    upstreamProxyPort_ = numberField(upstreamBox, 1, 65535, QStringLiteral("upstreamProxyPort"));
    upstreamForm->addRow(tr("&Port:"), upstreamProxyPort_);
    upstreamProxyUsername_ = FormFields::technicalInput(upstreamBox, QStringLiteral("upstreamProxyUsername"));
    upstreamForm->addRow(tr("User&name:"), upstreamProxyUsername_);
    upstreamProxyPassword_ = FormFields::technicalInput(upstreamBox, QStringLiteral("upstreamProxyPassword"), QLineEdit::Password);
    upstreamProxyPassword_->setToolTip(
        tr("Stored in the protected configuration file, but not encrypted on disk or during proxy authentication."));
    upstreamForm->addRow(tr("Pass&word:"), upstreamProxyPassword_);
    upstreamProxyInfo_ = new QLabel(upstreamBox);
    upstreamProxyInfo_->setObjectName(QStringLiteral("upstreamProxyInfo"));
    upstreamProxyInfo_->setWordWrap(true);
    upstreamProxyInfo_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    upstreamForm->addRow(upstreamProxyInfo_);
    const auto updateUpstreamProxyType = [this](const QString& type) {
        const bool http = type == QStringLiteral("http");
        const int defaultPort = defaultProxyPort(type);
        if (upstreamProxyPort_->value() == upstreamProxySuggestedPort_) {
            upstreamProxyPort_->setValue(defaultPort);
        }
        upstreamProxySuggestedPort_ = defaultPort;
        upstreamProxyInfo_->setText(http
            ? tr("HTTP proxy: plain DNS and DoT use TCP CONNECT; DoH and ODoH use HTTP proxying. "
                 "DoQ and DNSCrypt are unsupported. Queries fail rather than falling back directly.")
            : tr("SOCKS5: plain DNS and DoT use TCP tunnels; DoH and ODoH require an HTTP proxy. "
                 "DoQ and DNSCrypt are unsupported. Queries fail rather than falling back directly."));
    };
    connect(upstreamProxyType_, &QComboBox::currentTextChanged, this, updateUpstreamProxyType);
    updateUpstreamProxyType(upstreamProxyType_->currentText());
}

void SettingsPage::buildServiceTab(QVBoxLayout* service) {
    auto* serviceLayout = section(service, tr("Windows Service"), QStringLiteral("system-log"));
    auto* serviceBox = serviceLayout->parentWidget();
    auto* serviceStatusRow = new QHBoxLayout();
    serviceStatus_ = new QLabel(tr("Service status: checking…"), serviceBox);
    serviceStatus_->setObjectName(QStringLiteral("windowsServiceStatus"));
    serviceStatus_->setWordWrap(true);
    serviceStatusRow->addWidget(serviceStatus_, 1);
    serviceStatusRow->addWidget(actionButton(tr("Refresh"), &SettingsPage::refreshServiceStatusRequested));
    serviceLayout->addLayout(serviceStatusRow);
    auto* controls = new QGridLayout;
    controls->addWidget(actionButton(tr("Start Service"), &SettingsPage::startServiceRequested), 0, 0);
    controls->addWidget(actionButton(tr("Stop Service"), &SettingsPage::stopServiceRequested), 0, 1);
    controls->addWidget(actionButton(tr("Enable Automatic Start"), &SettingsPage::enableServiceAutostartRequested), 1, 0);
    controls->addWidget(actionButton(tr("Disable Automatic Start"), &SettingsPage::disableServiceAutostartRequested), 1, 1);
    controls->addWidget(actionButton(tr("Install Windows Service"), &SettingsPage::installServiceRequested), 2, 0);
    controls->addWidget(actionButton(tr("Uninstall Windows Service"), &SettingsPage::uninstallServiceRequested), 2, 1);
    serviceLayout->addLayout(controls);
    serviceLayout->addWidget(hint(tr("Service actions are independent of saving the configuration. Disabling automatic start leaves the service manually startable and does not stop it.")));
}

void SettingsPage::setServiceStatus(const QString& text) {
    serviceStatus_->setText(text);
}

void SettingsPage::setValues(const Config& config) {
    forwardProxyCheck_->setChecked(config.forwardProxy.enabled);
    forwardProxyPort_->setValue(config.forwardProxy.port);
    forwardProxyUsername_->setText(QString::fromStdString(config.forwardProxy.username));
    forwardProxyPassword_->setText(QString::fromStdString(config.forwardProxy.password));
    forwardProxyMaxClients_->setValue(config.forwardProxy.maxClients);
    forwardProxyIdleTimeout_->setValue(config.forwardProxy.idleTimeoutSeconds);
    forwardProxyAllowPlainHttp_->setChecked(config.forwardProxy.allowPlainHttp);
    upstreamProxyCheck_->setChecked(config.upstreamProxy.enabled);
    upstreamProxyType_->setCurrentText(QString::fromStdString(config.upstreamProxy.type));
    upstreamProxyAddress_->setText(QString::fromStdString(config.upstreamProxy.address));
    upstreamProxySuggestedPort_ = defaultProxyPort(upstreamProxyType_->currentText());
    upstreamProxyPort_->setValue(config.upstreamProxy.port == 0 ? upstreamProxySuggestedPort_
                                                               : config.upstreamProxy.port);
    upstreamProxyUsername_->setText(QString::fromStdString(config.upstreamProxy.username));
    upstreamProxyPassword_->setText(QString::fromStdString(config.upstreamProxy.password));
    portSpin_->setValue(config.listenPort);
    cacheSpin_->setValue(static_cast<int>(config.cacheEntries));
    minTtlSpin_->setValue(static_cast<int>(config.minTtl));
    maxTtlSpin_->setValue(static_cast<int>(config.maxTtl));
    negativeTtlSpin_->setValue(static_cast<int>(config.negativeTtl));
    systemDnsCheck_->setChecked(config.systemDns);
    ipv6Check_->setChecked(config.ipv6Loopback);
    leakPreventCheck_->setChecked(config.preventDnsLeaks);
    testHostname_->setText(QString::fromStdString(config.testHostname));
    concurrentChecks_->setValue(config.concurrentServerChecks);
    clearOnChange_->setChecked(config.clearDnsCacheOnChange);
    injectedDns_->setChecked(config.interceptInjectedDns);
    blockResolverTcp_->setChecked(config.blockSystemDnsTcp);
    portalAndLocal_->setChecked(config.captivePortalAndLocalBypass);
    dnssecCheck_->setChecked(config.dnssecValidation);
    autostartCheck_->setChecked(config.autostart);
    closeToTrayCheck_->setChecked(config.closeToTray);
    logLevelCombo_->setCurrentText(QString::fromStdString(config.logLevel));
    logFileEdit_->setText(QString::fromStdString(config.logFile));
    const QueryLogSettings queryLog = loadQueryLogSettings();
    {
        const QSignalBlocker blockCheck(queryLogCheck_);
        const QSignalBlocker blockFilter(queryLogFilterCombo_);
        queryLogCheck_->setChecked(queryLog.enabled);
        const int index = queryLogFilterCombo_->findData(queryLog.statusFilter);
        queryLogFilterCombo_->setCurrentIndex(index >= 0 ? index : 0);
    }
}

void SettingsPage::applyTo(Config& config) const {
    config.forwardProxy.enabled = forwardProxyCheck_->isChecked();
    config.forwardProxy.port = static_cast<uint16_t>(forwardProxyPort_->value());
    config.forwardProxy.username = forwardProxyUsername_->text().toStdString();
    config.forwardProxy.password = forwardProxyPassword_->text().toStdString();
    config.forwardProxy.maxClients = static_cast<uint16_t>(forwardProxyMaxClients_->value());
    config.forwardProxy.idleTimeoutSeconds = static_cast<uint16_t>(forwardProxyIdleTimeout_->value());
    config.forwardProxy.allowPlainHttp = forwardProxyAllowPlainHttp_->isChecked();
    config.upstreamProxy.enabled = upstreamProxyCheck_->isChecked();
    config.upstreamProxy.type = upstreamProxyType_->currentText().toStdString();
    config.upstreamProxy.address = upstreamProxyAddress_->text().trimmed().toStdString();
    config.upstreamProxy.port = static_cast<uint16_t>(upstreamProxyPort_->value());
    config.upstreamProxy.username = upstreamProxyUsername_->text().toStdString();
    config.upstreamProxy.password = upstreamProxyPassword_->text().toStdString();
    config.listenPort = static_cast<uint16_t>(portSpin_->value());
    config.cacheEntries = static_cast<std::size_t>(cacheSpin_->value());
    config.minTtl = static_cast<uint32_t>(minTtlSpin_->value());
    config.maxTtl = static_cast<uint32_t>(maxTtlSpin_->value());
    config.negativeTtl = static_cast<uint32_t>(negativeTtlSpin_->value());
    config.systemDns = systemDnsCheck_->isChecked();
    config.ipv6Loopback = ipv6Check_->isChecked();
    config.preventDnsLeaks = leakPreventCheck_->isChecked();
    config.testHostname = testHostname_->text().trimmed().toStdString();
    config.concurrentServerChecks = concurrentChecks_->value();
    config.clearDnsCacheOnChange = clearOnChange_->isChecked();
    config.interceptInjectedDns = injectedDns_->isChecked();
    config.blockSystemDnsTcp = blockResolverTcp_->isChecked();
    config.captivePortalAndLocalBypass = portalAndLocal_->isChecked();
    config.dnssecValidation = dnssecCheck_->isChecked();
    config.autostart = autostartCheck_->isChecked();
    config.closeToTray = closeToTrayCheck_->isChecked();
    config.logLevel = logLevelCombo_->currentText().toStdString();
    config.logFile = logFileEdit_->text().trimmed().toStdString();
}
