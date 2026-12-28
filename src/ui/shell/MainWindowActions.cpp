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
#include <QDialog>
#include <QHBoxLayout>
#include <QIcon>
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
#include "ui/models/UpstreamTestFeedback.h"
#include "ui/shell/ServiceControl.h"
#include "ui/shell/StatusPresenter.h"
#include "ui/theme/Theme.h"
#include "ui/shell/TrayLifecycle.h"
#include "ui/pages/QueryLogPage.h"
#include "ui/pages/RulesPage.h"
#include "ui/pages/ServersPoolsPage.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/SystemLogPage.h"
#include "ui/dialogs/WizardDialog.h"
#include "version.h"
#include "core/config/CacheClear.h"
#include "core/shared/Text.h"
#include "core/platform/SystemDns.h"

void MainWindow::addUpstream() {
    if (!guardWrites()) return;
    UpstreamConfig server;
    if (!serversPoolsPage_->runUpstreamDialog(server, session_.saved().testHostname)) return;
    if (config_->commitNewUpstream(server)) {
        refreshUpstreams();
        refreshDefaultTargetCombo();
    }
}

void MainWindow::addPersonalUpstream(const QString& name, quint16 port) {
    if (!guardWrites()) return;
    UpstreamConfig server;
    server.name = name.toStdString();
    server.type = "plain";
    server.address = "127.0.0.1";
    server.port = port;
    if (config_->commitNewUpstream(server)) {
        refreshUpstreams();
        refreshDefaultTargetCombo();
    }
}

void MainWindow::editUpstreamById(const QString& id) {
    if (!config_->guardUpstreamWrites()) return;
    serversPoolsPage_->setUpstreamActionMessage(QString());
    const auto it = std::find_if(draft().upstreams.begin(), draft().upstreams.end(),
                                [&](const UpstreamConfig& u) {
                                    return QString::fromStdString(u.name) == id;
                                });
    if (it == draft().upstreams.end()) {
        refreshUpstreams();
        return;
    }
    const int row = static_cast<int>(std::distance(draft().upstreams.begin(), it));
    UpstreamConfig server = *it;
    if (serversPoolsPage_->runUpstreamDialog(server, session_.saved().testHostname)) {
        if (commitEditedUpstream(server, row)) {
            refreshUpstreams();
            refreshDefaultTargetCombo();
            refreshPools();
            refreshRules();
        }
    }
}

void MainWindow::deleteUpstreams(const QStringList& ids) {
    if (!config_->guardUpstreamWrites()) return;
    serversPoolsPage_->setUpstreamActionMessage(QString());
    if (ids.isEmpty()) return;
    if (!serversPoolsPage_->confirmDelete(tr("Delete Servers"), ids.size())) return;
    config_->deleteUpstreams(ids);
    refreshUpstreams();
    refreshDefaultTargetCombo();
    refreshPools();
    refreshRules();
    serversPoolsPage_->clearUpstreamSelection();
}

void MainWindow::testUpstreams(const QStringList& ids) {
    if (ids.isEmpty()) return;
    resolverJobs_->setConcurrentChecks(session_.saved().concurrentServerChecks);
    resolverJobs_->setProbe(serverProbe(session_.saved().testHostname));
    for (const QString& id : ids) {
        const auto it = std::find_if(draft().upstreams.begin(), draft().upstreams.end(),
                                    [&](const UpstreamConfig& u) {
                                        return QString::fromStdString(u.name) == id;
                                    });
        if (it == draft().upstreams.end()) continue;
        const auto feedback = upstreamtest::pendingFeedback(*it);
        serversPoolsPage_->setUpstreamStatus(feedback.id, feedback.text,
                                              ServersPoolsPage::UpstreamStatusStyle::Neutral);
        resolverJobs_->startPing(*it, pingRequests_.begin(*it));
    }
}

void MainWindow::addPool() {
    if (!guardWrites()) return;
    PoolConfig pool;
    if (!serversPoolsPage_->runPoolDialog(pool, draft().upstreams)) return;
    session_.mutateDraft([&pool](Config& c) { c.pools.push_back(pool); });
    refreshPools();
    refreshDefaultTargetCombo();
}

void MainWindow::editPoolById(const QString& id) {
    if (!guardWrites()) return;
    const auto it = std::find_if(draft().pools.begin(), draft().pools.end(),
                                [&](const PoolConfig& p) {
                                    return QString::fromStdString(p.name) == id;
                                });
    if (it == draft().pools.end()) {
        refreshPools();
        return;
    }
    const int row = static_cast<int>(std::distance(draft().pools.begin(), it));
    PoolConfig pool = *it;
    if (serversPoolsPage_->runPoolDialog(pool, draft().upstreams)) {
        commitEditedPool(pool, row);
        refreshPools();
        refreshDefaultTargetCombo();
        refreshRules();
    }
}

void MainWindow::deletePools(const QStringList& ids) {
    if (!guardWrites()) return;
    if (ids.isEmpty()) return;
    if (!serversPoolsPage_->confirmDelete(tr("Delete Pools"), ids.size())) return;
    config_->deletePools(ids);
    refreshPools();
    refreshDefaultTargetCombo();
    refreshRules();
    serversPoolsPage_->clearPoolSelection();
}

void MainWindow::addRule() {
    if (!guardWrites()) return;
    RuleConfig rule;
    if (!rulesPage_->runRuleDialog(rule, draft().upstreams, draft().pools,
                                   ServiceControl::listNetworkInterfaces())) return;
    session_.addRule(rule);
    refreshRules();
}

void MainWindow::editRule() {
    if (!guardWrites()) return;
    int row = rulesPage_->selectedRow();
    if (row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    RuleConfig rule = draft().rules[static_cast<size_t>(row)];
    if (!rulesPage_->runRuleDialog(rule, draft().upstreams, draft().pools,
                                   ServiceControl::listNetworkInterfaces())) return;
    session_.mutateDraft([&rule, row](Config& c) { c.rules[static_cast<size_t>(row)] = rule; });
    refreshRules();
}

void MainWindow::deleteRule() {
    if (!guardWrites()) return;
    int row = rulesPage_->selectedRow();
    if (row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    if (draft().rules[row].isDefaultRule) return;
    session_.mutateDraft([row](Config& c) { c.rules.erase(c.rules.begin() + row); });
    refreshRules();
}

void MainWindow::moveRule(int row, int delta) {
    if (!guardWrites()) return;
    const int count = static_cast<int>(draft().rules.size());
    if (row < 0 || row >= count || draft().rules[row].isDefaultRule) return;
    const int target = row + delta;
    if (target < 0 || target >= count || draft().rules[target].isDefaultRule) return;
    session_.mutateDraft([row, target](Config& c) { std::swap(c.rules[row], c.rules[target]); });
    refreshRules();
    rulesPage_->selectRow(target);
}

void MainWindow::runFirstStartWizard() {
    if (!guardWrites()) return;
    WizardDialog wizard(this);
    if (wizard.exec() != QDialog::Accepted) return;
    const auto reason = tr("The setup wizard replaces your current configuration.");
    if (session_.state() == ConfigSession::State::Loaded && !confirmReplacement(reason)) return;
    if (!confirmDiscardDraft(reason)) return;
    QString error;
    if (!session_.finishWizard(wizard.resultConfig(), error)) {
        showError(tr("Could not save the configuration: %1").arg(error));
        return;
    }
    populate();
    // Save & Start is only offered when the engine is not already running; an
    // already-running engine is never stopped by the wizard.
    if (!engine_.running()) {
        const QMessageBox::StandardButton start = QMessageBox::question(
            this, tr("Start Engine"),
            tr("The configuration was saved. Start the engine now?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (start == QMessageBox::Yes) {
            onToggleEngine();
        }
    } else {
        QMessageBox::information(this, tr("Saved"),
                                 tr("The configuration was saved. It will be used the next time the engine starts."));
    }
}
void MainWindow::openPublicResolversBrowser() {
    if (!guardWrites()) return;
    serversPoolsPage_->runPublicResolversDialog(draft(), session_.saved(), [this] {
        // The dialog edits the draft through the reference it was given; only
        // the dirty flag and the views need updating. Persistence stays an
        // explicit Save action.
        session_.markDirty();
        refreshUpstreams();
        refreshPools();
        refreshDefaultTargetCombo();
    });
}
void MainWindow::onAbout() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("About 9NS"));
    dlg.setWindowIcon(QIcon(QStringLiteral(":/icons/9ns-mark.svg")));

    auto* layout = new QVBoxLayout(&dlg);

    auto* content = new QHBoxLayout();
    auto* iconLabel = new QLabel(&dlg);
    iconLabel->setPixmap(QIcon(QStringLiteral(":/icons/9ns-mark.svg")).pixmap(64, 64));
    iconLabel->setFixedSize(64, 64);
    content->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* summary = new QLabel(&dlg);
    summary->setTextFormat(Qt::RichText);
    summary->setWordWrap(true);
    summary->setTextInteractionFlags(Qt::TextBrowserInteraction);
    summary->setOpenExternalLinks(true);
    summary->setMinimumWidth(520);
    summary->setText(tr("<h3>9NS v%1</h3>"
                        "<p>Modern Encrypted System DNS Client & Proxy.</p>"
                        "<ul>"
                        "<li><b>Protocols:</b> Plain DNS, DNS over HTTPS (DoH / HTTP/2), DNS over TLS (DoT), DNS over QUIC (DoQ), Oblivious DoH (ODoH), DNSCrypt v2, Anonymized Relays.</li>"
                        "<li><b>Routing:</b> Flexible wildcard rules, hosts files, custom actions (Process, Block, Bypass, Local IP).</li>"
                        "<li><b>Pools:</b> Failover, Round Robin, Fastest (Lowest Latency), Random strategies.</li>"
                        "<li><b>Security:</b> Full DNSSEC AD validation & signature checks, DNS Leak Protection (multi-homed resolution suppression), System DNS dual-stack redirection.</li>"
                        "<li><b>Public Resolvers:</b> Live repository browser supporting 1,000+ public resolvers and relays.</li>"
                        "<li><b>Service:</b> Windows background service support.</li>"
                        "</ul>"
                        "<p><b>Donate (BTC):</b> <a href=\"bitcoin:%2\">%2</a></p>")
                      .arg(QString::fromLatin1(NS9_VERSION),
                           QString::fromLatin1(Donate::kBtcAddress)));
    content->addWidget(summary, 1);
    layout->addLayout(content);

    layout->addWidget(Donate::createBtcAddressSection(&dlg));

    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    auto* closeBtn = new QPushButton(QObject::tr("Close"), &dlg);
    closeBtn->setDefault(true);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    buttons->addWidget(closeBtn);
    layout->addLayout(buttons);

    dlg.exec();
}
// --- delegates: the shell keeps its slots and private helpers as one-line
// forwards so menu/shortcut wiring and call sites are unchanged (P7) ---
void MainWindow::applyRuntimeConfig(const Config& config) {
    runtimeConfig_ = config;
}

void MainWindow::loadConfigFile() {
    config_->loadConfigFile();
}

bool MainWindow::guardWrites() {
    return config_->guardWrites();
}

bool MainWindow::confirmDiscardDraft(const QString& reason) {
    return config_->confirmDiscardDraft(reason);
}

bool MainWindow::confirmReplacement(const QString& reason) {
    return config_->confirmReplacement(reason);
}

bool MainWindow::commitEditedUpstream(const UpstreamConfig& server, int row) {
    return config_->commitEditedUpstream(server, row);
}

bool MainWindow::commitEditedPool(const PoolConfig& pool, int row) {
    return config_->commitEditedPool(pool, row);
}

bool MainWindow::openLog() {
    return config_->openLog();
}

void MainWindow::onSaveConfig() {
    config_->onSaveConfig();
}

void MainWindow::onReloadConfig() {
    config_->onReloadConfig();
}

void MainWindow::onImportConfig() {
    config_->onImportConfig();
}

void MainWindow::onExportConfig() {
    config_->onExportConfig();
}

void MainWindow::onOpenLogFolder() {
    config_->onOpenLogFolder();
}

void MainWindow::installWindowsService() {
    service_->installWindowsService();
}

void MainWindow::uninstallWindowsService() {
    service_->uninstallWindowsService();
}

void MainWindow::startWindowsService() {
    service_->startWindowsService();
}

void MainWindow::stopWindowsService() {
    service_->stopWindowsService();
}

void MainWindow::enableWindowsServiceAutostart() {
    service_->enableWindowsServiceAutostart();
}

void MainWindow::disableWindowsServiceAutostart() {
    service_->disableWindowsServiceAutostart();
}

void MainWindow::refreshWindowsServiceStatus() {
    service_->refreshWindowsServiceStatus();
}

void MainWindow::showError(const QString& message) {
    status_->showError(message);
}

void MainWindow::showPlainInfo(const QString& title, const QString& message) {
    status_->showPlainInfo(title, message);
}

void MainWindow::showStatus(const QString& message) {
    status_->showStatus(message);
}

// --- state rendering: the window collects engine state, the presenter renders
// and the tray shows it (P7: the window formats no status text) ---
void MainWindow::updateState() {
    StatusPresenter::ViewState s;
    s.running = engine_.running();
    s.port = engine_.port();
    s.systemDnsActive = engine_.systemDnsActive();
    s.systemDnsConfigured = runtimeConfig_.systemDns;
    s.forwardProxyEnabled = engine_.forwardProxyEnabled();
    s.forwardProxyRunning = engine_.forwardProxyRunning();
    s.forwardProxyPort = engine_.forwardProxyPort();
    s.savedProxyEnabled = session_.saved().forwardProxy.enabled;
    if (engine_.resolver()) {
        s.cacheHits = engine_.resolver()->cache().hits();
        s.cacheMisses = engine_.resolver()->cache().misses();
    }
    status_->renderState(s);
    chrome_->setCacheAvailable(s.running && engine_.resolver());
    if (tray_) tray_->setRunning(s.running, s.port);
}

void MainWindow::updateFooterMetrics() {
    uint64_t hits = 0;
    uint64_t misses = 0;
    if (engine_.resolver()) {
        hits = engine_.resolver()->cache().hits();
        misses = engine_.resolver()->cache().misses();
    }
    status_->updateMetrics(hits, misses, session_.saved().forwardProxy.enabled);
}
