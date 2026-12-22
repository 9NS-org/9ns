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
#include <QSettings>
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
#include "ui/models/ServerTestSummary.h"
#include "ui/shell/RuleSelection.h"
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

namespace {

QString qstr(const std::string& text) {
    return QString::fromStdString(text);
}

bool loadSidebarCollapsed() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                             QStringLiteral("9NS"), QStringLiteral("9NS"));
    return settings.value(QStringLiteral("ui/sidebarCollapsed"), false).toBool();
}

void saveSidebarCollapsed(bool collapsed) {
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                       QStringLiteral("9NS"), QStringLiteral("9NS"));
    settings.setValue(QStringLiteral("ui/sidebarCollapsed"), collapsed);
}
}  // namespace
void MainWindow::buildMenuBar() {
    chrome_->buildMenuBar();
    queryLogPageAction_ = chrome_->queryLogPageAction();
    systemLogPageAction_ = chrome_->systemLogPageAction();
}

void MainWindow::buildHeaderCard(QVBoxLayout* mainLayout) {
    chrome_->buildHeaderCard(mainLayout);
    headerStatusBadge_ = chrome_->widgets().statusBadge;
    headerDirtyLabel_ = chrome_->widgets().dirtyLabel;
    toggleEngineBtn_ = chrome_->widgets().toggleEngineBtn;
    flushCacheBtn_ = chrome_->widgets().flushCacheBtn;
    publicResolversBtn_ = chrome_->widgets().publicResolversBtn;
    status_->bindStateControls(headerStatusBadge_, toggleEngineBtn_);
}

void MainWindow::buildUi() {
    setWindowTitle(tr("9NS - Advanced System DNS Client"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/9ns-mark.svg")));
    resize(1120, 760);

    buildMenuBar();
    // status_ is used by buildHeaderCard(); it must exist before the header is built.
    status_ = std::make_unique<StatusPresenter>(statusBar(), this);

    auto* central = new QWidget(this);
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(10, 8, 10, 10);
    mainLayout->setSpacing(8);

    buildHeaderCard(mainLayout);

    // Persistent error banner for a failed configuration load.
    errorBanner_ = new QWidget(central);
    errorBanner_->setObjectName(QStringLiteral("errorBanner"));
    errorBanner_->setStyleSheet(QStringLiteral(
        "#errorBanner {"
        "  background-color: #FEF2F2;"
        "  border: 1px solid #FECACA;"
        "  border-radius: 8px;"
        "  padding: 10px 12px;"
        "}"));
    auto* errorLayout = new QHBoxLayout(errorBanner_);
    errorLayout->setContentsMargins(12, 8, 12, 8);
    errorBannerLabel_ = new QLabel(errorBanner_);
    errorBannerLabel_->setWordWrap(true);
    errorBannerLabel_->setStyleSheet(QStringLiteral("color: #991B1B;"));
    errorLayout->addWidget(errorBannerLabel_, 1);

    auto* errorButtons = new QHBoxLayout();
    auto* openDataBtn = new QPushButton(tr("Open Data Folder"), errorBanner_);
    connect(openDataBtn, &QPushButton::clicked, this, &MainWindow::onOpenLogFolder);
    auto* reloadBtn = new QPushButton(tr("Reload"), errorBanner_);
    connect(reloadBtn, &QPushButton::clicked, this, &MainWindow::onReloadConfig);
    auto* importBtn = new QPushButton(tr("Import Replacement..."), errorBanner_);
    connect(importBtn, &QPushButton::clicked, this, &MainWindow::onImportConfig);
    errorButtons->addWidget(openDataBtn);
    errorButtons->addWidget(reloadBtn);
    errorButtons->addWidget(importBtn);
    errorLayout->addLayout(errorButtons);
    errorBanner_->setVisible(false);
    mainLayout->addWidget(errorBanner_);

    // Sidebar + page stack. 
    auto* body = new QHBoxLayout();
    body->setSpacing(Theme::spacingNormal());
    chrome_->buildSidebar(body);
    sidebarPanel_ = chrome_->widgets().sidebarPanel;
    sidebar_ = chrome_->widgets().sidebar;
    sidebarToggle_ = chrome_->widgets().sidebarToggle;

    stack_ = new QStackedWidget(central);
    logsTabs_ = new QTabWidget(stack_);
    logsTabs_->setObjectName(QStringLiteral("logsTabs"));
    logsTabs_->setDocumentMode(true);
    logsTabs_->setUsesScrollButtons(true);
    queryLogPage_ = new QueryLogPage(logsTabs_);
    systemLogPage_ = new SystemLogPage(logsTabs_);
    logsTabs_->addTab(queryLogPage_, QIcon(QStringLiteral(":/icons/query-log.svg")), tr("Query Log"));
    logsTabs_->addTab(systemLogPage_, QIcon(QStringLiteral(":/icons/system-log.svg")), tr("System Log"));
    serversPoolsPage_ = new ServersPoolsPage(stack_);
    rulesPage_ = serversPoolsPage_->rulesPage();
    settingsPage_ = new SettingsPage(stack_);

    stack_->addWidget(logsTabs_);
    stack_->addWidget(serversPoolsPage_);
    stack_->addWidget(settingsPage_);

    // Sidebar selects the form only; in-form tabs keep their current page.
    connect(sidebar_, &QListWidget::currentRowChanged, this, [this](int row) {
        switch (row) {
            case 0:
                stack_->setCurrentWidget(logsTabs_);
                break;
            case 1:
                stack_->setCurrentWidget(serversPoolsPage_);
                break;
            case 2:
                stack_->setCurrentWidget(settingsPage_);
                break;
            default:
                break;
        }
    });

    body->addWidget(sidebarPanel_);
    body->addWidget(stack_, 1);
    mainLayout->addLayout(body, 1);

    setCentralWidget(central);
    status_->setEmptyHintSink([this](const QString& hint) { queryLogPage_->setEmptyHint(hint); });
    updateFooterMetrics();

    // Model ownership stays here so the Engine sink outlives the pages.
    queryLogModel_ = new QueryLogModel(this);
    queryFilterProxy_ = new QueryLogFilterProxyModel(this);
    queryFilterProxy_->setSourceModel(queryLogModel_);
    queryLogPage_->setModels(queryLogModel_, queryFilterProxy_);

    // Background reachability tests. The probe is the real transport; results
    // come back on this thread and are matched by stable upstream identity.
    resolverJobs_ = new ResolverJobs(serverProbe(session_.saved().testHostname), this);
    connect(resolverJobs_, &ResolverJobs::pingFinished, this, [this](const PingResult& result) {
        if (!pingRequests_.accept(result, draft().upstreams)) {
            return;  // superseded request or changed endpoint
        }
        const QString id = QString::fromStdString(result.config.name);
        bool exists = false;
        for (const auto& up : draft().upstreams) {
            if (up.name == result.config.name) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            return;  // the upstream was edited, renamed or deleted while testing
        }
        if (result.ok) {
            serversPoolsPage_->setUpstreamStatus(id, tr("%1 ms").arg(result.rttMs), false);
        } else {
            serversPoolsPage_->setUpstreamStatus(id, tr("Failed"), true);
        }
        if (!bulkTestPending_.remove(id)) return;
        bulkTestResults_.insert(id, result.ok);
        if (!bulkTestPending_.isEmpty()) return;
        QVector<QPair<QString, bool>> summary;
        summary.reserve(bulkTestResults_.size());
        for (auto it = bulkTestResults_.cbegin(); it != bulkTestResults_.cend(); ++it) {
            summary.append({it.key(), it.value()});
        }
        serversPoolsPage_->showInfoBox(tr("Server Test"), summarizeTestResults(summary));
    });

    wirePages();
    queryLogPage_->setLogDisplayEnabled(loadQueryLogSettings().enabled);

    auto addPageAction = [this](const QString& title, const QKeySequence& shortcut,
                                int sidebarRow, std::function<void()> showTab) {
        QAction* action = new QAction(title, this);
        action->setShortcut(shortcut);
        connect(action, &QAction::triggered, this, [this, sidebarRow, showTab] {
            navigateToForm(sidebarRow);
            showTab();
        });
        addAction(action);
    };
    addAction(queryLogPageAction_);
    addPageAction(tr("DNS Servers"), QKeySequence(Qt::CTRL | Qt::Key_2), 1,
                  [this] { serversPoolsPage_->showDnsServersTab(); });
    addPageAction(tr("Pools"), QKeySequence(Qt::CTRL | Qt::Key_3), 1,
                  [this] { serversPoolsPage_->showPoolsTab(); });
    addPageAction(tr("Rules"), QKeySequence(Qt::CTRL | Qt::Key_4), 1,
                  [this] { serversPoolsPage_->showRulesTab(); });
    addPageAction(tr("Settings"), QKeySequence(Qt::CTRL | Qt::Key_5), 2, [] {});
    addAction(systemLogPageAction_);

    QAction* findAction = new QAction(tr("Find in Query Log"), this);
    findAction->setShortcut(QKeySequence::Find);
    connect(findAction, &QAction::triggered, this, [this] {
        if (stack_->currentWidget() == logsTabs_ && logsTabs_->currentIndex() == 1) {
            systemLogPage_->focusSearch();
            return;
        }
        navigateToForm(0);
        logsTabs_->setCurrentIndex(0);
        queryLogPage_->focusSearch();
    });
    addAction(findAction);

    setSidebarCollapsed(loadSidebarCollapsed());
    sidebar_->setCurrentRow(0);
}
void MainWindow::setSidebarCollapsed(bool collapsed) {
    chrome_->setSidebarCollapsed(collapsed);
}


void MainWindow::navigateToForm(int sidebarRow) {
    if (sidebar_->currentRow() != sidebarRow) {
        sidebar_->setCurrentRow(sidebarRow);
    } else {
        // setCurrentRow is a no-op when unchanged; still ensure the form is up.
        switch (sidebarRow) {
            case 0:
                stack_->setCurrentWidget(logsTabs_);
                break;
            case 1:
                stack_->setCurrentWidget(serversPoolsPage_);
                break;
            case 2:
                stack_->setCurrentWidget(settingsPage_);
                break;
            default:
                break;
        }
    }
}
void MainWindow::wirePages() {
    // Query Log
    connect(queryLogPage_, &QueryLogPage::searchChanged, queryFilterProxy_, &QueryLogFilterProxyModel::setDomainFilter);
    connect(queryLogPage_, &QueryLogPage::statusFilterChanged, queryFilterProxy_, &QueryLogFilterProxyModel::setStatusFilter);
    connect(queryLogPage_, &QueryLogPage::inspectRequested, this, [this](const ResolveEvent& event) {
        queryLogPage_->runInspectDialog(event);
    });
    connect(queryLogPage_, &QueryLogPage::addToRuleRequested, this, &MainWindow::addDomainToRuleFromLog);
    connect(queryLogPage_, &QueryLogPage::blockDomainRequested, this, &MainWindow::blockDomainFromLog);
    connect(queryLogPage_, &QueryLogPage::bypassDomainRequested, this, &MainWindow::bypassDomainFromLog);
    connect(queryLogPage_, &QueryLogPage::clearRequested, this, &MainWindow::onClearLog);
    // Per-user Query Log display preferences: applied live, persisted immediately.
    connect(settingsPage_, &SettingsPage::queryLogDisplayChanged, queryLogPage_,
            &QueryLogPage::setLogDisplayEnabled);
    connect(queryLogPage_, &QueryLogPage::statusFilterChanged, this, [](const QString& status) {
        QueryLogSettings settings = loadQueryLogSettings();
        settings.statusFilter = status;
        saveQueryLogSettings(settings);
    });

    // Servers & Pools
    connect(serversPoolsPage_, &ServersPoolsPage::addUpstreamRequested, this, &MainWindow::addUpstream);
    connect(serversPoolsPage_, &ServersPoolsPage::editUpstreamRequested, this, &MainWindow::editUpstreamById);
    connect(serversPoolsPage_, &ServersPoolsPage::deleteUpstreamsRequested, this, &MainWindow::deleteUpstreams);
    connect(serversPoolsPage_, &ServersPoolsPage::testUpstreamsRequested, this, &MainWindow::testUpstreams);
    connect(serversPoolsPage_, &ServersPoolsPage::addPoolRequested, this, &MainWindow::addPool);
    connect(serversPoolsPage_, &ServersPoolsPage::editPoolRequested, this, &MainWindow::editPoolById);
    connect(serversPoolsPage_, &ServersPoolsPage::deletePoolsRequested, this, &MainWindow::deletePools);
    connect(serversPoolsPage_, &ServersPoolsPage::openPublicResolversRequested, this, &MainWindow::openPublicResolversBrowser);
    connect(serversPoolsPage_, &ServersPoolsPage::defaultTargetChanged, this, [this](const QString& name) {
        session_.mutateDraft([&name](Config& c) {
            c.defaultTarget = name.toStdString();
            c.defaultUpstream = c.defaultTarget;
        });
    });

    // Rules
    connect(rulesPage_, &RulesPage::addRequested, this, &MainWindow::addRule);
    connect(rulesPage_, &RulesPage::editRequested, this, &MainWindow::editRule);
    connect(rulesPage_, &RulesPage::deleteRequested, this, &MainWindow::deleteRule);
    connect(rulesPage_, &RulesPage::moveRequested, this, &MainWindow::moveRule);

    // Settings
    connect(settingsPage_, &SettingsPage::saveRequested, this, &MainWindow::onSaveConfig);
    connect(settingsPage_, &SettingsPage::reloadRequested, this, &MainWindow::onReloadConfig);
    connect(settingsPage_, &SettingsPage::installServiceRequested, this, &MainWindow::installWindowsService);
    connect(settingsPage_, &SettingsPage::uninstallServiceRequested, this, &MainWindow::uninstallWindowsService);
    connect(settingsPage_, &SettingsPage::startServiceRequested, this, &MainWindow::startWindowsService);
    connect(settingsPage_, &SettingsPage::stopServiceRequested, this, &MainWindow::stopWindowsService);
    connect(settingsPage_, &SettingsPage::enableServiceAutostartRequested, this, &MainWindow::enableWindowsServiceAutostart);
    connect(settingsPage_, &SettingsPage::disableServiceAutostartRequested, this, &MainWindow::disableWindowsServiceAutostart);
    connect(settingsPage_, &SettingsPage::refreshServiceStatusRequested, this, &MainWindow::refreshWindowsServiceStatus);
    connect(settingsPage_, &SettingsPage::openDataFolderRequested, this, &MainWindow::onOpenLogFolder);

    // Log
    connect(systemLogPage_, &SystemLogPage::openDataFolderRequested, this, &MainWindow::onOpenLogFolder);
}
void MainWindow::rebuildErrorBanner() {
    if (!errorBanner_) {
        return;
    }
    const bool failed = session_.state() == ConfigSession::State::Failed;
    errorBanner_->setVisible(failed);
    if (!failed) {
        return;
    }
    errorBannerLabel_->setText(
        tr("<b>Configuration could not be loaded:</b> %1<br>"
           "Changes, saving and the setup wizard are disabled until this is resolved.")
            .arg(session_.loadError().toHtmlEscaped()));
}

void MainWindow::populate() {
    settingsPage_->setValues(draft());
    refreshUpstreams();
    refreshPools();
    refreshDefaultTargetCombo();
    refreshRules();
}

void MainWindow::refreshUpstreams() {
    // Refresh rebuilds rows and clears their Testing state. Invalidate all
    // pending results, including a deleted/re-added server with the same name.
    pingRequests_.clear();
    if (resolverJobs_) {
        resolverJobs_->cancelAll();
    }
    serversPoolsPage_->setUpstreams(draft().upstreams);
}

void MainWindow::refreshPools() {
    serversPoolsPage_->setPools(draft().pools);
}

void MainWindow::refreshDefaultTargetCombo() {
    QList<QPair<QString, QString>> targets;
    for (const auto& p : draft().pools) {
        targets.append({tr("[Pool] %1").arg(QString::fromStdString(p.name)),
                        QString::fromStdString(p.name)});
    }
    for (const auto& u : draft().upstreams) {
        targets.append({tr("[Server] %1").arg(QString::fromStdString(u.name)),
                        QString::fromStdString(u.name)});
    }
    const std::string cur = !draft().defaultTarget.empty() ? draft().defaultTarget : draft().defaultUpstream;
    serversPoolsPage_->setDefaultTargets(targets, cur);
}

void MainWindow::refreshRules() {
    if (!rulesPage_) return;
    const int previous = rulesPage_->selectedRow();
    rulesPage_->setRules(draft().rules);
    const auto isOrdinary = [this](int row) {
        return row >= 0 && row < static_cast<int>(draft().rules.size()) &&
               !draft().rules[static_cast<size_t>(row)].isDefaultRule;
    };
    int row = isOrdinary(previous) ? previous : -1;
    if (row < 0) {
        const QString saved = ruleSelection::readSelectedRuleName();
        if (!saved.isEmpty()) {
            for (int i = 0; i < static_cast<int>(draft().rules.size()); ++i) {
                if (!isOrdinary(i)) continue;
                const RuleConfig& rule = draft().rules[static_cast<size_t>(i)];
                if (ruleSelection::displayName(rule, i) == saved) {
                    row = i;
                    break;
                }
            }
        }
    }
    if (row < 0) {
        for (int i = 0; i < static_cast<int>(draft().rules.size()); ++i) {
            if (isOrdinary(i)) {
                row = i;
                break;
            }
        }
    }
    if (row >= 0) rulesPage_->selectRow(row);
    if (tray_) tray_->refreshRuleMenu();
}

Config MainWindow::settingsFromUi() const {
    Config cfg = draft();
    settingsPage_->applyTo(cfg);
    cfg.defaultTarget = serversPoolsPage_->defaultTarget();
    cfg.defaultUpstream = cfg.defaultTarget;
    return cfg;
}
