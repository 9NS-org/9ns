#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include "linux/Desktop.h"
#endif

#include "ui/MainWindow.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#ifdef _WIN32
#include <QLibrary>
#endif
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include "ui/Donate.h"
#include "ui/DeletionPlan.h"
#include "ui/ForwardProxyStatusWidget.h"
#include "ui/PoolDialog.h"
#include "ui/PublicResolversDialog.h"
#include "ui/QueryDetailsDialog.h"
#include "ui/QueryLogFilterProxyModel.h"
#include "ui/QueryLogSettings.h"
#include "ui/ResolverJobs.h"
#include "ui/ServerProbe.h"
#include "ui/ServerTestSummary.h"
#include "ui/RuleDialog.h"
#include "ui/ServerDialog.h"
#include "ui/StatusMetricsWidget.h"
#include "ui/Theme.h"
#include "ui/pages/QueryLogPage.h"
#include "ui/pages/RulesPage.h"
#include "ui/pages/ServersPoolsPage.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/SystemLogPage.h"
#include "version.h"
#include "core/CacheClear.h"
#include "core/Text.h"
#include "core/SystemDns.h"
#ifdef _WIN32
#include "core/WindowsService.h"
#endif
#include "ui/WizardDialog.h"

namespace {

QString qstr(const std::string& text) {
    return QString::fromStdString(text);
}

std::filesystem::path resolveLogPath(const std::filesystem::path& dataDir, const std::string& name) {
    if (name.empty()) {
        return {};
    }
    const std::filesystem::path relative = std::filesystem::path(name).lexically_normal();
    if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()) {
        throw std::runtime_error("log_file must be a file name inside the data folder");
    }
    for (const auto& part : relative) {
        if (part == "..") {
            throw std::runtime_error("log_file must not leave the data folder");
        }
    }
    return (dataDir / relative).lexically_normal();
}

QIcon createStatusIcon(const QColor& color) {
    QIcon baseIcon(QStringLiteral(":/icons/9ns-mark.svg"));
    QPixmap pixmap = baseIcon.pixmap(32, 32);
    if (pixmap.isNull()) {
        pixmap = QPixmap(32, 32);
        pixmap.fill(Qt::transparent);
    }
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(color);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawEllipse(18, 18, 12, 12);
    return QIcon(pixmap);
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

#ifdef _WIN32
// Returns false and fills error when the Run-key write fails.
bool setAutostartRegistry(bool enable, QString& error) {
    HKEY hKey = nullptr;
    const wchar_t* subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subkey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        error = QObject::tr("cannot open the Run registry key (error %1)").arg(GetLastError());
        return false;
    }
    bool ok = true;
    if (enable) {
        std::wstring path(MAX_PATH, L'\0');
        const DWORD len = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        path.resize(len);
        const std::wstring cmd = L"\"" + path + L"\"";
        ok = RegSetValueExW(hKey, L"9NS", 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        const LSTATUS status = RegDeleteValueW(hKey, L"9NS");
        // Deleting a value that is not there is not a failure.
        ok = (status == ERROR_SUCCESS) || (status == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    if (!ok) {
        error = QObject::tr("cannot update the Run registry key (error %1)").arg(GetLastError());
    }
    return ok;
}
#endif

}  // namespace

MainWindow::MainWindow(Logger& logger, Engine& engine, std::filesystem::path configPath, QWidget* parent)
    : QMainWindow(parent), logger_(logger), engine_(engine), configPath_(std::move(configPath)),
      session_(configPath_) {
    buildUi();

    connect(this, &MainWindow::logReceived, this, &MainWindow::appendLog, Qt::QueuedConnection);
    connect(this, &MainWindow::eventReceived, this, &MainWindow::onEventHandled, Qt::QueuedConnection);
    connect(&session_, &ConfigSession::changed, this, &MainWindow::onSessionChanged);
    connect(&session_, &ConfigSession::dnsCacheClearRequested, this, [this] {
        const bool ok = clearAfterChange([this] {
            if (auto* resolver = engine_.resolver()) resolver->cache().flush();
        }, [] {
#ifdef _WIN32
            wchar_t dir[MAX_PATH]{};
            const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
            if (!n || n >= MAX_PATH) return false;
            QLibrary dll(QString::fromWCharArray(dir) + QStringLiteral("/dnsapi.dll"));
            using Flush = BOOL (WINAPI*)();
            const auto flush = reinterpret_cast<Flush>(dll.resolve("DnsFlushResolverCache"));
            return flush && flush() != FALSE;
#else
            // nscd is not universally present; the engine cache was already flushed.
            return true;
#endif
        });
        if (!ok) logger_.log(Logger::Level::Error, "Windows DNS cache flush failed after configuration change");
    });

    logger_.setSink([this](const std::string& line) { emit logReceived(qstr(line)); });

    loadConfigFile();
    populate();
    if (!openLog()) {
        showError(tr("Cannot open log file: %1").arg(logError_));
    }
    setupTrayIcon();
    refreshWindowsServiceStatus();

    // Stats timer
    metricsTimer_ = new QTimer(this);
    connect(metricsTimer_, &QTimer::timeout, this, &MainWindow::updateFooterMetrics);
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
    if (!quitting_ && draft().closeToTray && trayIcon_ && trayIcon_->isVisible()) {
        // Hiding to the tray keeps the draft; only a true Exit prompts.
        hide();
        trayIcon_->showMessage(tr("9NS Running"),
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
    if (headerDirtyLabel_) {
        if (session_.writesBlocked()) {
            headerDirtyLabel_->setText(tr("Configuration blocked"));
            headerDirtyLabel_->setStyleSheet(QStringLiteral("color: #B91C1C; font-size: 11px; font-weight: bold;"));
        } else if (session_.isDirty()) {
            headerDirtyLabel_->setText(tr("Unsaved changes — takes effect on next start"));
            headerDirtyLabel_->setStyleSheet(QStringLiteral("color: #B45309; font-size: 11px; font-weight: bold;"));
        } else {
            headerDirtyLabel_->setText(tr("Saved"));
            headerDirtyLabel_->setStyleSheet(QStringLiteral("color: #64748B; font-size: 11px;"));
        }
    }
    updateState();
}

void MainWindow::buildMenuBar() {
    auto* bar = menuBar();

    // File
    auto* fileMenu = bar->addMenu(tr("&File"));
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/save.svg")), tr("&Save Settings"), QKeySequence::Save, this, &MainWindow::onSaveConfig);
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), tr("&Import Configuration..."), QKeySequence::Open, this, &MainWindow::onImportConfig);
    fileMenu->addAction(tr("&Export Configuration..."), this, &MainWindow::onExportConfig);
    fileMenu->addSeparator();
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/9ns-mark.svg")), tr("&About 9NS..."), this, &MainWindow::onAbout);
    fileMenu->addSeparator();
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), tr("&Reload Configuration"), this, &MainWindow::onReloadConfig);
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), tr("E&xit"), QKeySequence::Quit, this, &MainWindow::quitApp);

    // Configuration
    auto* cfgMenu = bar->addMenu(tr("&Configuration"));
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/flush.svg")), tr("&Flush DNS Cache"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this, &MainWindow::onFlushCache);
    cfgMenu->addSeparator();
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/globe.svg")), tr("&Public Resolvers & Relays (Web Import)..."), QKeySequence(Qt::CTRL | Qt::Key_R), this, &MainWindow::openPublicResolversBrowser);
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/wizard.svg")), tr("&First-Start Setup Wizard..."), this, &MainWindow::runFirstStartWizard);
    cfgMenu->addSeparator();
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), tr("Add DNS &Server..."), this, &MainWindow::addUpstream);
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), tr("Add Server &Pool..."), this, &MainWindow::addPool);
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), tr("Add DNS &Rule..."), this, &MainWindow::addRule);
    cfgMenu->addSeparator();

    // Logs submenu under Configuration
    auto* logsMenu = cfgMenu->addMenu(QIcon(QStringLiteral(":/icons/system-log.svg")), tr("&Logs"));
    queryLogPageAction_ = logsMenu->addAction(QIcon(QStringLiteral(":/icons/query-log.svg")), tr("View &Live Query Log"), QKeySequence(Qt::CTRL | Qt::Key_1), this, [this] {
        navigateToForm(0);
        logsTabs_->setCurrentIndex(0);
    });
    systemLogPageAction_ = logsMenu->addAction(QIcon(QStringLiteral(":/icons/system-log.svg")), tr("View System &Log"), QKeySequence(Qt::CTRL | Qt::Key_6), this, [this] {
        navigateToForm(0);
        logsTabs_->setCurrentIndex(1);
    });
    logsMenu->addSeparator();
    logsMenu->addAction(QIcon(QStringLiteral(":/icons/clear.svg")), tr("&Clear Live Query Log"), this, &MainWindow::onClearLog);
    logsMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), tr("&Open Logs & Data Folder..."), this, &MainWindow::onOpenLogFolder);
    cfgMenu->addSeparator();

    // Service actions under Configuration
#ifdef _WIN32
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/start.svg")), tr("&Install Windows Service"), this, &MainWindow::installWindowsService);
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), tr("&Uninstall Windows Service"), this, &MainWindow::uninstallWindowsService);
#else
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/start.svg")), tr("&Enable System Service"), this, &MainWindow::enableWindowsServiceAutostart);
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), tr("&Disable System Service"), this, &MainWindow::disableWindowsServiceAutostart);
#endif
    cfgMenu->addSeparator();

    // Minimize to System Tray under Configuration
    cfgMenu->addAction(tr("&Minimize to System Tray"), this, [this] {
        if (trayIcon_ && trayIcon_->isVisible()) hide();
    });
}

void MainWindow::buildHeaderCard(QVBoxLayout* mainLayout) {
    auto* headerCard = new QWidget(this);
    headerCard->setObjectName(QStringLiteral("headerCard"));
    headerCard->setStyleSheet(QStringLiteral(
        "#headerCard {"
        "  background-color: #FFFFFF;"
        "  border: 1px solid #E2E8F0;"
        "  border-radius: 8px;"
        "  padding: 6px 14px;"
        "}"
    ));
    auto* layout = new QHBoxLayout(headerCard);
    layout->setContentsMargins(10, 6, 10, 6);
    layout->setSpacing(12);

    auto* logoLabel = new QLabel(headerCard);
    logoLabel->setPixmap(QIcon(QStringLiteral(":/icons/9ns-mark.svg")).pixmap(32, 32));
    logoLabel->setFixedSize(32, 32);

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(0);
    auto* titleLabel = new QLabel(QStringLiteral("<b style='font-size: 15px; color: #0F172A;'>9NS</b> <span style='font-size: 11px; color: #64748B;'>v%1</span>").arg(QString::fromLatin1(NS9_VERSION)), headerCard);
    auto* subLabel = new QLabel(tr("Encrypted DNS Client & System Protection"), headerCard);
    subLabel->setStyleSheet(QStringLiteral("color: #64748B; font-size: 11px;"));
    titleCol->addWidget(titleLabel);
    titleCol->addWidget(subLabel);

    headerStatusBadge_ = new QLabel(headerCard);
    headerStatusBadge_->setAlignment(Qt::AlignCenter);

    headerDirtyLabel_ = new QLabel(headerCard);
    headerDirtyLabel_->setAlignment(Qt::AlignCenter);
    headerDirtyLabel_->setStyleSheet(QStringLiteral("color: #64748B; font-size: 11px;"));

    layout->addWidget(logoLabel);
    layout->addLayout(titleCol);
    layout->addSpacing(8);
    layout->addWidget(headerStatusBadge_);
    layout->addWidget(headerDirtyLabel_);
    layout->addStretch(1);

    auto* saveBtn = new QPushButton(QIcon(QStringLiteral(":/icons/save.svg")), tr("Save Changes"), headerCard);
    saveBtn->setToolTip(tr("Save the configuration to disk (Ctrl+S)"));
    connect(saveBtn, &QPushButton::clicked, this, &MainWindow::onSaveConfig);
    layout->addWidget(saveBtn);

    toggleEngineBtn_ = new QPushButton(headerCard);
    toggleEngineBtn_->setCursor(Qt::PointingHandCursor);
    connect(toggleEngineBtn_, &QPushButton::clicked, this, &MainWindow::onToggleEngine);
    layout->addWidget(toggleEngineBtn_);

    flushCacheBtn_ = new QPushButton(QIcon(QStringLiteral(":/icons/flush.svg")), tr("Flush Cache"), headerCard);
    flushCacheBtn_->setToolTip(tr("Flush DNS Reply Cache"));
    connect(flushCacheBtn_, &QPushButton::clicked, this, &MainWindow::onFlushCache);
    layout->addWidget(flushCacheBtn_);

    publicResolversBtn_ = new QPushButton(QIcon(QStringLiteral(":/icons/globe.svg")), tr("Public Resolvers"), headerCard);
    publicResolversBtn_->setToolTip(tr("Browse & Benchmark Public DNS Resolvers (Ctrl+R)"));
    connect(publicResolversBtn_, &QPushButton::clicked, this, &MainWindow::openPublicResolversBrowser);
    layout->addWidget(publicResolversBtn_);

    mainLayout->addWidget(headerCard);
}

void MainWindow::buildUi() {
    setWindowTitle(tr("9NS - Advanced System DNS Client"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/9ns-mark.svg")));
    resize(1120, 760);

    buildMenuBar();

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

    sidebarPanel_ = new QWidget(central);
    auto* sidebarLayout = new QVBoxLayout(sidebarPanel_);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(Theme::spacingSmall());

    sidebarToggle_ = new QPushButton(sidebarPanel_);
    sidebarToggle_->setObjectName(QStringLiteral("sidebarToggle"));
    sidebarToggle_->setCursor(Qt::PointingHandCursor);
    sidebarToggle_->setFocusPolicy(Qt::TabFocus);
    connect(sidebarToggle_, &QPushButton::clicked, this, [this] {
        setSidebarCollapsed(!sidebarCollapsed_);
    });
    sidebarLayout->addWidget(sidebarToggle_);

    sidebar_ = new QListWidget(sidebarPanel_);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->setMovement(QListView::Static);
    sidebar_->setSpacing(2);
    sidebar_->setAccessibleName(tr("Primary navigation"));
    sidebar_->setStyleSheet(QStringLiteral(
        "#sidebar {"
        "  background-color: #FFFFFF;"
        "  border: 1px solid #E2E8F0;"
        "  border-radius: 8px;"
        "  padding: 6px;"
        "}"
        "#sidebar:focus { border: 2px solid palette(highlight); }"
        "#sidebar::item {"
        "  padding: 10px 12px;"
        "  border-radius: 6px;"
        "  color: #334155;"
        "  margin: 1px 2px;"
        "}"
        "#sidebar::item:hover { background-color: #F1F5F9; }"
        "#sidebar::item:selected {"
        "  background-color: #0D9488;"
        "  color: #FFFFFF;"
        "  font-weight: bold;"
        "}"));
    if (Theme::isHighContrast()) {
        sidebar_->setStyleSheet(QString());
    }
    sidebarLayout->addWidget(sidebar_, 1);

    auto addSidebarEntry = [this](const QString& label, const QIcon& icon, const QString& key) {
        auto* item = new QListWidgetItem(icon, label, sidebar_);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, label);
        item->setToolTip(label);
        item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    };
    addSidebarEntry(tr("Logs"), QIcon(QStringLiteral(":/icons/query-log.svg")), QStringLiteral("logs"));
    addSidebarEntry(tr("DNS"), QIcon(QStringLiteral(":/icons/servers.svg")), QStringLiteral("dns"));
    addSidebarEntry(tr("Settings"), QIcon(QStringLiteral(":/icons/settings.svg")), QStringLiteral("settings"));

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
    forwardProxyStatusWidget_ = new ForwardProxyStatusWidget(this);
    footerMessageLabel_ = new QLabel(this);
    footerMessageLabel_->setTextFormat(Qt::PlainText);
    footerMessageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footerMessageTimer_ = new QTimer(this);
    footerMessageTimer_->setSingleShot(true);
    connect(footerMessageTimer_, &QTimer::timeout, footerMessageLabel_, &QLabel::clear);
    footerMetricsWidget_ = new StatusMetricsWidget(this);
    // Temporary feedback occupies the middle without hiding proxy status.
    statusBar()->addPermanentWidget(forwardProxyStatusWidget_);
    statusBar()->addPermanentWidget(footerMessageLabel_, 1);
    statusBar()->addPermanentWidget(footerMetricsWidget_);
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
        QMessageBox::information(this, tr("Server Test"), summarizeTestResults(summary));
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
    sidebarCollapsed_ = collapsed;
    const int width = collapsed ? 56 : Theme::sidebarWidth();
    sidebarPanel_->setFixedWidth(width);
    sidebar_->setFixedWidth(width);
    for (int i = 0; i < sidebar_->count(); ++i) {
        QListWidgetItem* item = sidebar_->item(i);
        const QString label = item->data(Qt::UserRole + 1).toString();
        item->setText(collapsed ? QString() : label);
        item->setToolTip(label);
        item->setTextAlignment(collapsed ? (Qt::AlignHCenter | Qt::AlignVCenter)
                                         : (Qt::AlignLeft | Qt::AlignVCenter));
    }
    sidebarToggle_->setText(collapsed ? QStringLiteral("\u00bb") : QStringLiteral("\u00ab"));
    sidebarToggle_->setFixedWidth(width);
    sidebarToggle_->setToolTip(collapsed ? tr("Expand sidebar labels")
                                         : tr("Collapse sidebar to icons"));
    sidebarToggle_->setAccessibleName(collapsed ? tr("Expand sidebar")
                                                : tr("Collapse sidebar"));
    saveSidebarCollapsed(collapsed);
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
        QueryDetailsDialog dlg(event, this);
        dlg.exec();
    });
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
void MainWindow::setupTrayIcon() {
    trayIcon_ = new QSystemTrayIcon(createStatusIcon(Qt::gray), this);
    trayIcon_->setToolTip(tr("9NS - Stopped"));

    auto* trayMenu = new QMenu(this);
    trayMenu->addAction(tr("Open Window"), this, &MainWindow::showNormal);
    trayMenu->addAction(tr("Toggle Engine"), this, &MainWindow::onToggleEngine);
    trayMenu->addAction(tr("Flush Cache"), this, &MainWindow::onFlushCache);
    trayMenu->addSeparator();
    trayMenu->addAction(tr("Exit"), this, &MainWindow::quitApp);

    trayIcon_->setContextMenu(trayMenu);
    connect(trayIcon_, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);
    trayIcon_->show();
}

void MainWindow::onTrayActivated(int reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        if (isVisible()) {
            hide();
        } else {
            showNormal();
            activateWindow();
        }
    }
}

void MainWindow::loadConfigFile() {
    QString error;
    if (!session_.reload(error)) {
        // The session keeps the failure armed; the banner explains it and every
        // write path is blocked until the file is repaired or replaced.
        rebuildErrorBanner();
        showError(tr("Error loading config: ") + error);
        return;
    }
    rebuildErrorBanner();
}

bool MainWindow::guardWrites() {
    if (session_.writesBlocked()) {
        showError(tr("The configuration file could not be loaded (%1), so changes are disabled.\n"
                     "Repair the file in the data folder or import a replacement configuration.")
                      .arg(session_.loadError()));
        return false;
    }
    return true;
}

bool MainWindow::confirmDiscardDraft(const QString& reason) {
    if (!session_.isDirty()) {
        return true;
    }
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this, tr("Unsaved Changes"),
        tr("%1\n\nYou have unsaved configuration changes. Save them before continuing?").arg(reason),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (choice == QMessageBox::Cancel) {
        return false;
    }
    if (choice == QMessageBox::Save) {
        QString error;
        if (!session_.save(error)) {
            showError(tr("Could not save the configuration: %1").arg(error));
            return false;
        }
    }
    return true;
}

void MainWindow::applyRuntimeConfig(const Config& config) {
    runtimeConfig_ = config;
}

bool MainWindow::confirmReplacement(const QString& reason) {
    return QMessageBox::question(this, tr("Replace Configuration"),
                                 tr("%1\n\nReplace the current configuration?").arg(reason),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

bool MainWindow::commitEditedUpstream(const UpstreamConfig& server, int row) {
    if (server.name.empty()) {
        showError(tr("Every upstream needs a name."));
        return false;
    }
    const std::string oldName = draft().upstreams[static_cast<size_t>(row)].name;
    const bool renamed = (oldName != server.name);
    if (renamed) {
        for (const auto& other : draft().upstreams) {
            if (other.name == server.name) {
                showError(tr("An upstream named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return false;
            }
        }
        for (const auto& pool : draft().pools) {
            if (pool.name == server.name) {
                showError(tr("A pool named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return false;
            }
        }
    }

    // Validate the candidate before the draft is touched.
    Config candidate = draft();
    candidate.upstreams[static_cast<size_t>(row)] = server;
    if (renamed) {
        renameTargetReferences(candidate, oldName, server.name);
    }
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        showError(tr("The edited server is not usable: %1").arg(QString::fromUtf8(e.what())));
        return false;
    }

    session_.setDraft(std::move(candidate));
    return true;
}

bool MainWindow::commitEditedPool(const PoolConfig& pool, int row) {
    if (pool.name.empty()) {
        showError(tr("Every pool needs a name."));
        return false;
    }
    const std::string oldName = draft().pools[static_cast<size_t>(row)].name;
    const bool renamed = (oldName != pool.name);
    if (renamed) {
        for (const auto& other : draft().pools) {
            if (other.name == pool.name) {
                showError(tr("A pool named '%1' already exists.").arg(QString::fromStdString(pool.name)));
                return false;
            }
        }
        for (const auto& upstream : draft().upstreams) {
            if (upstream.name == pool.name) {
                showError(tr("An upstream named '%1' already exists.").arg(QString::fromStdString(pool.name)));
                return false;
            }
        }
    }

    Config candidate = draft();
    candidate.pools[static_cast<size_t>(row)] = pool;
    if (renamed) {
        renameTargetReferences(candidate, oldName, pool.name);
    }
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        showError(tr("The edited pool is not usable: %1").arg(QString::fromUtf8(e.what())));
        return false;
    }

    session_.setDraft(std::move(candidate));
    return true;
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
    rulesPage_->setRules(draft().rules);
}

Config MainWindow::settingsFromUi() const {
    Config cfg = draft();
    settingsPage_->applyTo(cfg);
    cfg.defaultTarget = serversPoolsPage_->defaultTarget();
    cfg.defaultUpstream = cfg.defaultTarget;
    return cfg;
}

void MainWindow::onSaveConfig() {
    if (!guardWrites()) return;
    session_.setDraft(settingsFromUi());
    QString error;
    if (!session_.save(error)) {
        showError(tr("Error saving settings: %1").arg(error));
        return;
    }
    // Application-only side effects are reported separately; a failure here
    // must not be presented as "everything succeeded".
    QStringList sideEffects;
    QString sideEffectError;
    if (!setAutostartRegistry(session_.draft().autostart, sideEffectError)) {
        sideEffects << tr("autostart: %1").arg(sideEffectError);
    }
    if (!openLog()) {
        sideEffects << tr("log file: %1").arg(logError_);
    }
    if (sideEffects.isEmpty()) {
        showStatus(tr("Settings saved successfully."));
    } else {
        // A side-effect failure is actionable, so it stays a deliberate dialog.
        QMessageBox::warning(this, tr("Saved with problems"),
                             tr("The configuration was saved, but some actions failed:\n%1")
                                 .arg(sideEffects.join(QStringLiteral("\n"))));
    }
}

void MainWindow::onReloadConfig() {
    if (!confirmDiscardDraft(tr("Reloading discards your unsaved changes."))) {
        return;
    }
    QString error;
    if (!session_.reload(error)) {
        rebuildErrorBanner();
        showError(tr("Could not reload the configuration: %1").arg(error));
        return;
    }
    rebuildErrorBanner();
    populate();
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
        // Stopping is always available, even when the draft is invalid.
        engine_.stop();
        updateState();
        return;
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

void MainWindow::updateState() {
    updateForwardProxyStatus();
    const bool running = engine_.running();
    QString hint;
    if (!running) {
        hint = tr("Click Start Engine to record new DNS queries.");
    } else if (!engine_.systemDnsActive()) {
        if (engine_.port() != 53) {
            hint = tr("Listening on port %1. Windows system DNS requires port 53.").arg(engine_.port());
        } else if (runtimeConfig_.systemDns) {
            hint = tr("Windows DNS setup failed. Check Log for details.");
        } else {
            hint = tr("For Windows queries, enable system DNS in Settings → DNS and restart the engine.");
        }
    }
    queryLogPage_->setEmptyHint(hint);

    if (running) {
        if (toggleEngineBtn_) {
            toggleEngineBtn_->setText(tr("Stop Engine"));
            toggleEngineBtn_->setIcon(QIcon(QStringLiteral(":/icons/stop.svg")));
            toggleEngineBtn_->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background-color: #FEF2F2;"
                "  color: #991B1B;"
                "  border: 1px solid #FECACA;"
                "  border-radius: 6px;"
                "  padding: 6px 14px;"
                "  font-weight: bold;"
                "}"
                "QPushButton:hover {"
                "  background-color: #FEE2E2;"
                "}"
            ));
        }

        if (headerStatusBadge_) {
            if (engine_.systemDnsActive()) {
                headerStatusBadge_->setText(tr("● Active — Port %1 | System DNS").arg(engine_.port()));
                headerStatusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #ECFDF5; color: #065F46; border: 1px solid #A7F3D0; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            } else if (runtimeConfig_.systemDns) {
                headerStatusBadge_->setText(tr("● Active — Port %1 | Manual DNS").arg(engine_.port()));
                headerStatusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #FFFBEB; color: #92400E; border: 1px solid #FDE68A; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            } else {
                headerStatusBadge_->setText(tr("● Active — Port %1").arg(engine_.port()));
                headerStatusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #EFF6FF; color: #1D4ED8; border: 1px solid #BFDBFE; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            }
        }

        if (engine_.forwardProxyEnabled()) {
            const QString forwardStatus = engine_.forwardProxyRunning()
                ? tr("Forward proxy: loopback port %1").arg(engine_.forwardProxyPort())
                : tr("Forward proxy: failed (see Log)");
            if (headerStatusBadge_) headerStatusBadge_->setText(headerStatusBadge_->text() + QStringLiteral(" | ") + forwardStatus);
        }
        if (trayIcon_) {
            trayIcon_->setIcon(createStatusIcon(QColor(34, 139, 34)));
            trayIcon_->setToolTip(tr("9NS - Running (Port %1)").arg(engine_.port()));
        }
    } else {
        if (toggleEngineBtn_) {
            toggleEngineBtn_->setText(tr("Start Engine"));
            toggleEngineBtn_->setIcon(QIcon(QStringLiteral(":/icons/start.svg")));
            toggleEngineBtn_->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background-color: #0D9488;"
                "  color: #FFFFFF;"
                "  border: none;"
                "  border-radius: 6px;"
                "  padding: 6px 14px;"
                "  font-weight: bold;"
                "}"
                "QPushButton:hover {"
                "  background-color: #0F766E;"
                "}"
            ));
        }

        if (headerStatusBadge_) {
            headerStatusBadge_->setText(tr("○ Protection Stopped"));
            headerStatusBadge_->setStyleSheet(QStringLiteral(
                "background-color: #F1F5F9; color: #64748B; border: 1px solid #E2E8F0; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
            ));
        }

        if (trayIcon_) {
            trayIcon_->setIcon(createStatusIcon(Qt::gray));
            trayIcon_->setToolTip(tr("9NS - Stopped"));
        }
        // Running-only metrics must not survive a stop and look like live data.
        totalQueries_ = 0;
        blockedQueries_ = 0;
        lastSecondQueries_ = 0;
        updateFooterMetrics();
    }
}

void MainWindow::onEventHandled(const ResolveEvent& ev) {
    queryLogModel_->addEvent(ev);
    totalQueries_++;
    if (ev.action == "Blocked") {
        blockedQueries_++;
    }
}

void MainWindow::updateForwardProxyStatus() {
    const bool running = engine_.running();
    const bool proxyEnabled = running ? engine_.forwardProxyEnabled() : session_.saved().forwardProxy.enabled;
    forwardProxyStatusWidget_->setForwardProxy(proxyEnabled, engine_.forwardProxyRunning(), running,
                                                engine_.forwardProxyPort());
}

void MainWindow::updateFooterMetrics() {
    updateForwardProxyStatus();
    double hitRate = -1.0;
    if (engine_.resolver()) {
        const uint64_t hits = engine_.resolver()->cache().hits();
        const uint64_t misses = engine_.resolver()->cache().misses();
        const uint64_t total = hits + misses;
        hitRate = (total > 0) ? (static_cast<double>(hits) / total * 100.0) : 0.0;
    }
    const uint64_t qps = totalQueries_ >= lastSecondQueries_ ? (totalQueries_ - lastSecondQueries_) : 0;
    lastSecondQueries_ = totalQueries_;
    footerMetricsWidget_->setMetrics(totalQueries_, blockedQueries_, qps,
                                     hitRate < 0 ? 0.0 : hitRate);
}

void MainWindow::addUpstream() {
    if (!guardWrites()) return;
    UpstreamConfig server;
    ServerDialog dlg(server, this, session_.saved().testHostname);
    if (dlg.exec() == QDialog::Accepted) {
        if (server.name.empty()) {
            showError(tr("Every upstream needs a name."));
            return;
        }
        for (const auto& other : draft().upstreams) {
            if (other.name == server.name) {
                showError(tr("An upstream named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return;
            }
        }
        for (const auto& pool : draft().pools) {
            if (pool.name == server.name) {
                showError(tr("A pool named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return;
            }
        }
        Config candidate = draft();
        candidate.upstreams.push_back(server);
        try {
            validateConfig(candidate);
        } catch (const std::exception& e) {
            showError(tr("The new server is not usable: %1").arg(QString::fromUtf8(e.what())));
            return;
        }
        session_.setDraft(std::move(candidate));
        refreshUpstreams();
        refreshDefaultTargetCombo();
    }
}

void MainWindow::editUpstreamById(const QString& id) {
    if (!guardWrites()) return;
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
    ServerDialog dlg(server, this, session_.saved().testHostname);
    if (dlg.exec() == QDialog::Accepted) {
        commitEditedUpstream(server, row);
        refreshUpstreams();
        refreshDefaultTargetCombo();
        refreshPools();
        refreshRules();
    }
}

void MainWindow::deleteUpstreams(const QStringList& ids) {
    if (!guardWrites()) return;
    if (ids.isEmpty()) return;
    const QString question = tr("Delete %n selected item(s)?", nullptr, ids.size());
    if (QMessageBox::question(this, tr("Delete Servers"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const auto plan = planUpstreamDeletion(draft(), ids);
    QStringList deleted, skipped;
    for (const auto& candidate : plan) {
        if (!candidate.dependents.isEmpty()) {
            skipped << tr("%1 (used by %2)").arg(candidate.id, candidate.dependents.join(QStringLiteral(", ")));
            continue;
        }
        if (draft().upstreams.size() <= 1) {
            skipped << tr("%1 (used by %2)").arg(candidate.id, tr("the last upstream cannot be removed"));
            continue;
        }
        const std::string name = candidate.id.toStdString();
        session_.mutateDraft([&name](Config& c) {
            std::erase_if(c.upstreams, [&](const UpstreamConfig& u) { return u.name == name; });
        });
        deleted << candidate.id;
    }
    refreshUpstreams();
    refreshDefaultTargetCombo();
    refreshPools();
    refreshRules();
    serversPoolsPage_->clearUpstreamSelection();
    const QString summary = tr("Deleted %1 of %2. Skipped: %3")
                                .arg(deleted.size())
                                .arg(ids.size())
                                .arg(skipped.isEmpty() ? tr("none") : skipped.join(QStringLiteral("; ")));
    if (deleted.isEmpty()) {
        showError(summary);
    } else {
        footerMessageLabel_->setText(summary);
        footerMessageTimer_->start(5000);
    }
}

void MainWindow::testUpstreams(const QStringList& ids) {
    if (ids.isEmpty()) return;
    resolverJobs_->setConcurrentChecks(session_.saved().concurrentServerChecks);
    resolverJobs_->setProbe(serverProbe(session_.saved().testHostname));
    bulkTestPending_.clear();
    bulkTestResults_.clear();
    for (const QString& id : ids) {
        const auto it = std::find_if(draft().upstreams.begin(), draft().upstreams.end(),
                                    [&](const UpstreamConfig& u) {
                                        return QString::fromStdString(u.name) == id;
                                    });
        if (it == draft().upstreams.end()) continue;
        serversPoolsPage_->setUpstreamStatus(id, tr("Testing…"), false);
        bulkTestPending_.insert(id);
        resolverJobs_->startPing(*it, pingRequests_.begin(*it));
    }
}

void MainWindow::addPool() {
    if (!guardWrites()) return;
    PoolConfig pool;
    PoolDialog dlg(pool, draft().upstreams, this);
    if (dlg.exec() == QDialog::Accepted) {
        session_.mutateDraft([&pool](Config& c) { c.pools.push_back(pool); });
        refreshPools();
        refreshDefaultTargetCombo();
    }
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
    PoolDialog dlg(pool, draft().upstreams, this);
    if (dlg.exec() == QDialog::Accepted) {
        commitEditedPool(pool, row);
        refreshPools();
        refreshDefaultTargetCombo();
        refreshRules();
    }
}

void MainWindow::deletePools(const QStringList& ids) {
    if (!guardWrites()) return;
    if (ids.isEmpty()) return;
    const QString question = tr("Delete %n selected item(s)?", nullptr, ids.size());
    if (QMessageBox::question(this, tr("Delete Pools"), question,
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const auto plan = planPoolDeletion(draft(), ids);
    QStringList deleted, skipped;
    for (const auto& candidate : plan) {
        if (!candidate.dependents.isEmpty()) {
            skipped << tr("%1 (used by %2)").arg(candidate.id, candidate.dependents.join(QStringLiteral(", ")));
            continue;
        }
        const std::string name = candidate.id.toStdString();
        session_.mutateDraft([&name](Config& c) {
            std::erase_if(c.pools, [&](const PoolConfig& p) { return p.name == name; });
        });
        deleted << candidate.id;
    }
    refreshPools();
    refreshDefaultTargetCombo();
    refreshRules();
    serversPoolsPage_->clearPoolSelection();
    const QString summary = tr("Deleted %1 of %2. Skipped: %3")
                                .arg(deleted.size())
                                .arg(ids.size())
                                .arg(skipped.isEmpty() ? tr("none") : skipped.join(QStringLiteral("; ")));
    if (deleted.isEmpty()) {
        showError(summary);
    } else {
        footerMessageLabel_->setText(summary);
        footerMessageTimer_->start(5000);
    }
}

void MainWindow::addRule() {
    if (!guardWrites()) return;
    RuleConfig rule;
    RuleDialog dlg(rule, draft().upstreams, draft().pools, SystemDns::listInterfaces(), this);
    if (dlg.exec() == QDialog::Accepted) {
        session_.addRule(rule);
        refreshRules();
    }
}

void MainWindow::editRule() {
    if (!guardWrites()) return;
    int row = rulesPage_->selectedRow();
    if (row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    RuleConfig rule = draft().rules[static_cast<size_t>(row)];
    RuleDialog dlg(rule, draft().upstreams, draft().pools, SystemDns::listInterfaces(), this);
    if (dlg.exec() == QDialog::Accepted) {
        session_.mutateDraft([&rule, row](Config& c) { c.rules[static_cast<size_t>(row)] = rule; });
        refreshRules();
    }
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

#ifdef _WIN32
void MainWindow::installWindowsService() {
    std::string err;
    if (service::installService(err)) {
        QMessageBox::information(this, tr("Service Installed"), tr("9NS background service installed successfully."));
    } else {
        showError(tr("Failed to install service: ") + QString::fromStdString(err));
    }
    refreshWindowsServiceStatus();
}

void MainWindow::uninstallWindowsService() {
    std::string err;
    if (service::uninstallService(err)) {
        QMessageBox::information(this, tr("Service Uninstalled"), tr("9NS background service removed."));
    } else {
        showError(tr("Failed to uninstall service: ") + QString::fromStdString(err));
    }
    refreshWindowsServiceStatus();
}
#else
void MainWindow::installWindowsService() {
    showPlainInfo(tr("System Service"), tr("The 9NS system service is installed with the package. Use Start Service to run it."));
}

void MainWindow::uninstallWindowsService() {
    showPlainInfo(tr("System Service"), tr("The 9NS system service is removed with the package. Use Stop Service to disable it first."));
}

static QString runSystemctl(const QStringList& args, bool& ok) {
    QProcess process;
    process.start(QStringLiteral("/usr/bin/systemctl"), args);
    process.waitForFinished(5000);
    ok = process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}
#endif

#ifdef _WIN32
void MainWindow::startWindowsService() {
    if (engine_.running()) {
        showError(tr("Stop the desktop DNS engine before starting the background service; both use the same DNS listener."));
        return;
    }
    std::string error;
    if (!service::startService(service::kServiceName, error))
        showError(tr("Could not start the 9NS service: ") + QString::fromStdString(error));
    else
        showStatus(tr("9NS service is running."));
    refreshWindowsServiceStatus();
}

void MainWindow::stopWindowsService() {
    std::string error;
    if (!service::stopService(service::kServiceName, error))
        showError(tr("Could not stop the 9NS service: ") + QString::fromStdString(error));
    else
        showStatus(tr("9NS service is stopped."));
    refreshWindowsServiceStatus();
}

void MainWindow::enableWindowsServiceAutostart() {
    std::string error;
    if (!service::setAutomaticStart(service::kServiceName, true, error))
        showError(tr("Could not enable automatic startup: ") + QString::fromStdString(error));
    else
        showStatus(tr("9NS service will start automatically with Windows."));
    refreshWindowsServiceStatus();
}

void MainWindow::disableWindowsServiceAutostart() {
    std::string error;
    if (!service::setAutomaticStart(service::kServiceName, false, error))
        showError(tr("Could not disable automatic startup: ") + QString::fromStdString(error));
    else
        showStatus(tr("Automatic startup disabled; the service remains manually startable."));
    refreshWindowsServiceStatus();
}

void MainWindow::refreshWindowsServiceStatus() {
    service::Status status;
    std::string error;
    if (!service::queryStatus(service::kServiceName, status, error)) {
        settingsPage_->setServiceStatus(tr("Service status unavailable: %1").arg(QString::fromStdString(error)));
        return;
    }
    QString state;
    switch (status.state) {
        case service::State::NotInstalled: state = tr("Not installed"); break;
        case service::State::Stopped: state = tr("Stopped"); break;
        case service::State::StartPending: state = tr("Starting"); break;
        case service::State::Running: state = tr("Running"); break;
        case service::State::StopPending: state = tr("Stopping"); break;
        case service::State::Paused: state = tr("Paused"); break;
        default: state = tr("Unknown state"); break;
    }
    QString startup;
    switch (status.startType) {
        case service::StartType::Automatic: startup = tr("Automatic start"); break;
        case service::StartType::Manual: startup = tr("Manual start"); break;
        case service::StartType::Disabled: startup = tr("Disabled"); break;
        case service::StartType::Boot: startup = tr("Boot start"); break;
        case service::StartType::System: startup = tr("System start"); break;
        default: startup = tr("Startup policy unavailable"); break;
    }
    settingsPage_->setServiceStatus(tr("Windows service: %1 — %2").arg(state, startup));
}
#else
void MainWindow::startWindowsService() {
    if (engine_.running()) {
        showError(tr("Stop the desktop DNS engine before starting the system service; both use the same DNS listener."));
        return;
    }
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("start"), QStringLiteral("9ns.service")}, ok);
    if (!ok) showError(tr("Could not start the 9NS service: ") + output);
    else showStatus(tr("9NS service is running."));
    refreshWindowsServiceStatus();
}

void MainWindow::stopWindowsService() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("stop"), QStringLiteral("9ns.service")}, ok);
    if (!ok) showError(tr("Could not stop the 9NS service: ") + output);
    else showStatus(tr("9NS service is stopped."));
    refreshWindowsServiceStatus();
}

void MainWindow::enableWindowsServiceAutostart() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("enable"), QStringLiteral("9ns.service")}, ok);
    if (!ok) showError(tr("Could not enable automatic startup: ") + output);
    else showStatus(tr("9NS service will start automatically at boot."));
    refreshWindowsServiceStatus();
}

void MainWindow::disableWindowsServiceAutostart() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("disable"), QStringLiteral("9ns.service")}, ok);
    if (!ok) showError(tr("Could not disable automatic startup: ") + output);
    else showStatus(tr("Automatic startup disabled; the service remains manually startable."));
    refreshWindowsServiceStatus();
}

void MainWindow::refreshWindowsServiceStatus() {
    bool active = false;
    const QString state = runSystemctl({QStringLiteral("is-active"), QStringLiteral("9ns.service")}, active);
    bool enabled = false;
    const QString startup = runSystemctl({QStringLiteral("is-enabled"), QStringLiteral("9ns.service")}, enabled);
    settingsPage_->setServiceStatus(tr("9ns.service: %1 — %2").arg(
        state.isEmpty() ? tr("unknown") : state, startup.isEmpty() ? tr("unknown") : startup));
}
#endif

void MainWindow::appendLog(const QString& line) {
    systemLogPage_->appendLine(line);
}

bool MainWindow::openLog() {
    try {
        const std::filesystem::path path = resolveLogPath(configPath_.parent_path(), draft().logFile);
        Logger::Level level = Logger::Level::Info;
        if (draft().logLevel == "error") level = Logger::Level::Error;
        if (draft().logLevel == "debug") level = Logger::Level::Debug;
        logger_.open(path, level);
        return true;
    } catch (const std::exception& e) {
        logError_ = QString::fromUtf8(e.what());
        return false;
    }
}

void MainWindow::showError(const QString& message) {
    // Messages embed untrusted config text (load errors, names, paths); show
    // them literally instead of letting Qt interpret rich text.
    QMessageBox box(QMessageBox::Critical, tr("Error"), message, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

// Information box that renders `message` literally: it may embed untrusted
// query-derived text (domains, paths) that must not become rich text.
void MainWindow::showPlainInfo(const QString& title, const QString& message) {
    QMessageBox box(QMessageBox::Information, title, message, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

void MainWindow::showStatus(const QString& message) {
    // Non-modal feedback: the user can keep working while the note is up.
    footerMessageLabel_->setText(message);
    footerMessageTimer_->start(5000);
}

void MainWindow::blockDomainFromLog(const QString& domain) {
    if (!guardWrites()) return;
    RuleConfig rule;
    rule.name = "Block " + domain.toStdString();
    rule.hostnames = {"*." + domain.toStdString(), domain.toStdString()};
    rule.action = "block";
    rule.blockMode = "nxdomain";
    // Query-derived rules join the same draft workflow as manual edits; nothing
    // is written to disk until the user saves.
    session_.addRule(rule);
    refreshRules();
    showPlainInfo(tr("Rule Added"),
                  tr("Rule created to block '%1' (mode: NXDOMAIN). It is part of your "
                     "unsaved changes; use Save to persist it.").arg(domain));
}

void MainWindow::bypassDomainFromLog(const QString& domain) {
    if (!guardWrites()) return;
    RuleConfig rule;
    rule.name = "Bypass " + domain.toStdString();
    rule.hostnames = {"*." + domain.toStdString(), domain.toStdString()};
    rule.action = "bypass";
    session_.addRule(rule);
    refreshRules();
    showPlainInfo(tr("Rule Added"),
                  tr("Rule created to bypass '%1' through system default adapter. It is "
                     "part of your unsaved changes; use Save to persist it.").arg(domain));
}

void MainWindow::openPublicResolversBrowser() {
    if (!guardWrites()) return;
    PublicResolversDialog dlg(draft(), session_.saved(), this);
    connect(&dlg, &PublicResolversDialog::configurationModified, this, [this] {
        // The dialog edits the draft through the reference it was given; only
        // the dirty flag and the views need updating. Persistence stays an
        // explicit Save action.
        session_.markDirty();
        refreshUpstreams();
        refreshPools();
        refreshDefaultTargetCombo();
    });
    dlg.exec();
}

void MainWindow::onImportConfig() {
    if (!confirmReplacement(tr("Importing a configuration replaces your current one."))) {
        return;
    }
    if (!confirmDiscardDraft(tr("Importing a configuration replaces your current one."))) {
        return;
    }
    QString file = QFileDialog::getOpenFileName(this, tr("Import Configuration"),
                                                configFileName(configPath_.parent_path()),
                                                tr("JSON Configuration (*.json)"));
    if (file.isEmpty()) return;

    // Explicit replacement: the session validates the candidate, backs up the
    // rejected original and aborts cleanly if anything fails.
    QString error;
    if (!session_.replaceFromFile(configFilePath(file), error)) {
        rebuildErrorBanner();
        showError(tr("Failed to import configuration: %1").arg(error));
        return;
    }
    rebuildErrorBanner();
    populate();
    updateState();
    QMessageBox::information(this, tr("Configuration Imported"), tr("Configuration successfully loaded."));
}

void MainWindow::onExportConfig() {
    QString file = QFileDialog::getSaveFileName(this, tr("Export Configuration"),
                                                configFileName(configPath_.parent_path() / "config.backup.json"),
                                                tr("JSON Configuration (*.json)"));
    if (file.isEmpty()) return;

    try {
        // Export what the user sees: the current draft plus any unsaved control edits.
        saveConfig(configFilePath(file), settingsFromUi());
        showPlainInfo(tr("Configuration Exported"), tr("Configuration saved to:\n%1").arg(file));
    } catch (const std::exception& e) {
        showError(tr("Failed to export configuration: ") + QString::fromStdString(e.what()));
    }
}

void MainWindow::onOpenLogFolder() {
    const std::filesystem::path folder = configPath_.parent_path();
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", folder.wstring().c_str(), nullptr, nullptr, SW_SHOW);
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(configFileName(folder)));
#endif
}

void MainWindow::onAbout() {
    QMessageBox msg(this);
    msg.setWindowTitle(tr("About 9NS"));
    msg.setIconPixmap(QIcon(QStringLiteral(":/icons/9ns-mark.svg")).pixmap(64, 64));
    msg.setText(tr("<h3>9NS v%1</h3>"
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
    msg.setTextInteractionFlags(Qt::TextBrowserInteraction);
    msg.exec();
}
