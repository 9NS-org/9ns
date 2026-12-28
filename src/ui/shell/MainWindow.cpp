#include "ui/shell/MainWindow.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <QAction>
#include <QApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include "ui/shell/ConfigLoadSave.h"
#include "ui/shell/WindowChrome.h"
#include "ui/widgets/Donate.h"
#include "ui/models/QueryLogFilterProxyModel.h"
#include "ui/models/QueryLogSettings.h"
#include "ui/models/ResolverJobs.h"
#include "ui/models/ServerProbe.h"
#include "ui/shell/ServiceControl.h"
#include "ui/shell/ServiceStatus.h"
#include "ui/shell/StatusPresenter.h"
#include "ui/theme/Theme.h"
#include "ui/shell/TrayLifecycle.h"
#include "ui/shell/RuleSelection.h"
#include "ui/pages/DnsCheckerPage.h"
#include "ui/pages/QueryLogPage.h"
#include "ui/pages/RulesPage.h"
#include "ui/pages/ServersPoolsPage.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/SystemLogPage.h"
#include "ui/dialogs/WizardDialog.h"
#include "version.h"
#include "core/config/CacheClear.h"
#include "core/net/Upstream.h"
#include "core/shared/Text.h"
#include "core/platform/SystemDns.h"

namespace {

QString qstr(const std::string& text) {
    return QString::fromStdString(text);
}

}  // namespace

MainWindow::MainWindow(Logger& logger, Engine& engine, std::filesystem::path configPath, QWidget* parent)
    : QMainWindow(parent), logger_(logger), engine_(engine), configPath_(std::move(configPath)),
      session_(configPath_) {
    service_ = std::make_unique<ServiceControl>(
        ServiceControl::Ui{
            [this](const QString& title, const QString& message) { showPlainInfo(title, message); },
            [this](const QString& message) { showError(message); },
            [this](const QString& message) { showStatus(message); },
            [this](const ServiceStatus& status) {
                if (settingsPage_) settingsPage_->setServiceStatus(status);
                if (status_) status_->setServiceStatus(status);
            },
            [this] { return engine_.running(); }},
        this);
    config_ = std::make_unique<ConfigLoadSave>(
        session_, logger_, configPath_, [this] { return settingsFromUi(); },
        ConfigLoadSave::Ui{
            [this](const QString& message) { showError(message); },
            [this](const QString& message) { showStatus(message); },
            [this](const QString& title, const QString& message) { showPlainInfo(title, message); },
            [this](const QString& message) {
                if (serversPoolsPage_) serversPoolsPage_->setUpstreamActionMessage(message, true);
            },
            [this] { rebuildErrorBanner(); },
            [this] { populate(); },
            [this] { updateState(); },
            [this] { refreshRules(); },
            [this] { return rulesPage_ ? rulesPage_->selectedRow() : -1; }},
        this);
    chrome_ = std::make_unique<WindowChrome>(this, WindowChrome::Actions{
        [this] { onSaveConfig(); },
        [this] { onImportConfig(); },
        [this] { onExportConfig(); },
        [this] { onAbout(); },
        [this] { onReloadConfig(); },
        [this] { quitApp(); },
        [this] { onFlushCache(); },
        [this] { openPublicResolversBrowser(); },
        [this] {
            navigateToForm(1);
            if (serversPoolsPage_) serversPoolsPage_->showPersonalTab();
        },
        [this] {
            navigateToForm(1);
            if (serversPoolsPage_) serversPoolsPage_->showDnsCheckerTab();
        },
        [this] { runFirstStartWizard(); },
        [this] { addUpstream(); },
        [this] { addPool(); },
        [this] { addRule(); },
        [this] { onClearLog(); },
        [this] { onOpenLogFolder(); },
        [this] { installWindowsService(); },
        [this] { uninstallWindowsService(); },
        [this] { enableWindowsServiceAutostart(); },
        [this] { disableWindowsServiceAutostart(); },
        [this] { onToggleEngine(); },
        [this] {
            if (tray_ && tray_->isVisible()) hide();
        },
        [this](int tab) {
            navigateToForm(0);
            logsTabs_->setCurrentIndex(tab);
        }});
    buildUi();

    connect(this, &MainWindow::logReceived, this, &MainWindow::appendLog, Qt::QueuedConnection);
    connect(this, &MainWindow::eventReceived, this, &MainWindow::onEventHandled, Qt::QueuedConnection);
    connect(&session_, &ConfigSession::changed, this, &MainWindow::onSessionChanged);
    connect(&session_, &ConfigSession::dnsCacheClearRequested, this, [this] {
        const bool ok = clearAfterChange([this] {
            if (auto* resolver = engine_.resolver()) resolver->cache().flush();
        }, [] { return ServiceControl::flushSystemDnsCache(); });
        if (!ok) logger_.log(Logger::Level::Error, "Windows DNS cache flush failed after configuration change");
    });

    logger_.setSink([this](const std::string& line) { emit logReceived(qstr(line)); });

    config_->loadConfigFile();
    populate();
    if (!config_->openLog()) {
        showError(tr("Cannot open log file: %1").arg(config_->logError()));
    }
    tray_ = std::make_unique<TrayLifecycle>(this, TrayLifecycle::Actions{
        [this] { onToggleEngine(); },
        [this] { onFlushCache(); },
        [this] { quitApp(); },
        [this] { return trayRuleItems(); },
        [this](int row) { selectRuleFromTray(row); }});
    tray_->setup();
    service_->refreshWindowsServiceStatus();

    // Stats timer
    metricsTimer_ = new QTimer(this);
    connect(metricsTimer_, &QTimer::timeout, this, [this] { updateFooterMetrics(); });
    metricsTimer_->start(1000);

    updateState();

    if (session_.needsWizard()) {
        QTimer::singleShot(0, this, [this] {
            if (session_.needsWizard() && !QApplication::activeModalWidget()) runFirstStartWizard();
        });
    }
}

MainWindow::~MainWindow() {
    if (engine_.resolver()) engine_.resolver()->setEventSink(nullptr);
    logger_.setSink(nullptr);
}


void MainWindow::closeEvent(QCloseEvent* event) {
    if (!quitting_ && draft().closeToTray && tray_ && tray_->isVisible()) {
        hide();
        tray_->showMessage(tr("9NS Running"),
                           tr("9NS is running in the system tray."),
                           QSystemTrayIcon::Information, 2000);
        event->ignore();
        return;
    }
    if (!confirmDiscardDraft(tr("Exiting 9NS discards your unsaved changes."))) {
        event->ignore();
        return;
    }
    event->accept();
}

void MainWindow::quitApp() {
    if (!confirmDiscardDraft(tr("Exiting 9NS discards your unsaved changes."))) {
        return;
    }
    quitting_ = true;
    close();
    qApp->quit();
}
void MainWindow::onSessionChanged() {
    rebuildErrorBanner();
    chrome_->setConfigState(session_.writesBlocked(), session_.isDirty());
    updateState();
}
void MainWindow::onFlushCache() {
    if (engine_.resolver()) {
        engine_.resolver()->cache().flush();
        logger_.log(Logger::Level::Info, "DNS cache flushed by user");
        showStatus(tr("The reply cache has been cleared."));
    }
}

void MainWindow::onClearLog() {
    queryLogModel_->clear();
}
void MainWindow::onToggleEngine() {
    if (engine_.running()) {
        engine_.stop();
        updateState();
        return;
    }
    if (service_) {
        service_->refreshWindowsServiceStatus();
        if (service_->serviceRunning()) {
            showError(tr("Stop the background service before starting the desktop DNS engine. Both cannot run simultaneously as they use the same DNS listener port."));
            return;
        }
    }
    if (!guardWrites()) return;
    Config candidate = settingsFromUi();
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        showError(tr("Cannot start engine: %1").arg(QString::fromUtf8(e.what())));
        return;
    }
    QString error;
    session_.setDraft(candidate);
    if (!session_.save(error)) {
        showError(tr("Cannot start engine: the configuration was not saved (%1)").arg(error));
        return;
    }
    try {
        engine_.start(candidate, [this](const ResolveEvent& ev) { emit eventReceived(ev); });
        applyRuntimeConfig(candidate);
    } catch (const std::exception& e) {
        showError(tr("Cannot start engine: %1").arg(QString::fromUtf8(e.what())));
    }
    updateState();
}
void MainWindow::onEventHandled(const ResolveEvent& ev) {
    queryLogModel_->addEvent(ev);
    status_->noteQuery(ev.action == "Blocked");
}
void MainWindow::appendLog(const QString& line) {
    systemLogPage_->appendLine(line);
}
std::vector<TrayLifecycle::RuleItem> MainWindow::trayRuleItems() {
    std::vector<TrayLifecycle::RuleItem> items;
    const int current = rulesPage_ ? rulesPage_->selectedRow() : -1;
    int firstOrdinary = -1;
    for (int i = 0; i < static_cast<int>(draft().rules.size()); ++i) {
        const RuleConfig& rule = draft().rules[static_cast<size_t>(i)];
        if (rule.isDefaultRule) continue;
        if (firstOrdinary < 0) firstOrdinary = i;
        items.push_back({ruleSelection::displayName(rule, i), i, false});
    }
    const bool currentIsOrdinary = current >= 0 &&
        current < static_cast<int>(draft().rules.size()) &&
        !draft().rules[static_cast<size_t>(current)].isDefaultRule;
    const int selected = currentIsOrdinary ? current : firstOrdinary;
    for (auto& item : items) item.selected = item.row == selected;
    return items;
}

void MainWindow::selectRuleFromTray(int row) {
    if (!rulesPage_ || row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    const RuleConfig& rule = draft().rules[static_cast<size_t>(row)];
    if (rule.isDefaultRule) return;
    rulesPage_->selectRow(row);
    const QString name = ruleSelection::displayName(rule, row);
    ruleSelection::writeSelectedRuleName(name);
    if (tray_) {
        QTimer::singleShot(0, tray_.get(), [this] {
            if (tray_) tray_->refreshRuleMenu();
        });
    }
    showStatus(tr("Selected rule: %1").arg(name));
}

void MainWindow::addDomainToRuleFromLog(const QString& domain) {
    if (!rulesPage_) {
        config_->addDomainToRule(domain);
        return;
    }
    config_->addDomainToRule(domain, rulesPage_->selectedRow());
}

void MainWindow::blockDomainFromLog(const QString& domain) {
    config_->blockDomain(domain);
}

void MainWindow::bypassDomainFromLog(const QString& domain) {
    config_->bypassDomain(domain);
}

DnsChecker::Endpoint MainWindow::engineEndpoint() const {
    DnsChecker::Endpoint endpoint;
    if (!engine_.running() || engine_.port() == 0) {
        return endpoint;
    }
    const uint16_t port = engine_.port();
    const std::string address = "127.0.0.1:" + std::to_string(port);
    endpoint.resolver = QStringLiteral("127.0.0.1:%1").arg(port);
    endpoint.exchange = [address](const dns::Bytes& query, dns::Bytes& response,
                                   std::string& error) {
        UpstreamConfig config;
        config.name = "9NS DNS Checker";
        config.type = "plain";
        config.address = address;
        auto upstream = Upstream::create(config);
        if (!upstream) {
            error = "No upstream is available";
            return false;
        }
        return upstream->exchange(query, response, error);
    };
    return endpoint;
}
