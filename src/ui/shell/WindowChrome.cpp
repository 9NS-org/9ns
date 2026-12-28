#include "ui/shell/WindowChrome.h"
#include <QAction>
#include <QCoreApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QString>
#include <QStyle>
#include <QVBoxLayout>
#include "ui/theme/Theme.h"
#include "version.h"

namespace {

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

}

void WindowChrome::buildMenuBar() {
    auto* bar = window_->menuBar();

    // File
    auto* fileMenu = bar->addMenu(QCoreApplication::translate("MainWindow", "&File"));
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/save.svg")), QCoreApplication::translate("MainWindow", "&Save Settings"), QKeySequence::Save, window_, [this] { actions_.onSaveConfig(); });
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QCoreApplication::translate("MainWindow", "&Import Configuration..."), QKeySequence::Open, window_, [this] { actions_.onImportConfig(); });
    fileMenu->addAction(QCoreApplication::translate("MainWindow", "&Export Configuration..."), window_, [this] { actions_.onExportConfig(); });
    fileMenu->addSeparator();
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/9ns-mark.svg")), QCoreApplication::translate("MainWindow", "&About 9NS..."), window_, [this] { actions_.onAbout(); });
    fileMenu->addSeparator();
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QCoreApplication::translate("MainWindow", "&Reload Configuration"), window_, [this] { actions_.onReloadConfig(); });
    fileMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), QCoreApplication::translate("MainWindow", "E&xit"), QKeySequence::Quit, window_, [this] { actions_.quitApp(); });

    // Configuration
    auto* cfgMenu = bar->addMenu(QCoreApplication::translate("MainWindow", "&Configuration"));
    widgets_.flushCacheAction = cfgMenu->addAction(QIcon(QStringLiteral(":/icons/flush.svg")), QCoreApplication::translate("MainWindow", "&Flush DNS Cache"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), window_, [this] { actions_.onFlushCache(); });
    cfgMenu->addSeparator();
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/globe.svg")), QCoreApplication::translate("MainWindow", "&Public Resolvers & Relays (Web Import)..."), QKeySequence(Qt::CTRL | Qt::Key_R), window_, [this] { actions_.openPublicResolversBrowser(); });
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/wizard.svg")), QCoreApplication::translate("MainWindow", "&First-Start Setup Wizard..."), window_, [this] { actions_.runFirstStartWizard(); });
    cfgMenu->addSeparator();
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), QCoreApplication::translate("MainWindow", "Add DNS &Server..."), window_, [this] { actions_.addUpstream(); });
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), QCoreApplication::translate("MainWindow", "Add Server &Pool..."), window_, [this] { actions_.addPool(); });
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/add.svg")), QCoreApplication::translate("MainWindow", "Add DNS &Rule..."), window_, [this] { actions_.addRule(); });
    cfgMenu->addSeparator();

    // Logs submenu under Configuration
    auto* logsMenu = cfgMenu->addMenu(QIcon(QStringLiteral(":/icons/system-log.svg")), QCoreApplication::translate("MainWindow", "&Logs"));
    widgets_.queryLogPageAction = logsMenu->addAction(QIcon(QStringLiteral(":/icons/query-log.svg")), QCoreApplication::translate("MainWindow", "View &Live Query Log"), QKeySequence(Qt::CTRL | Qt::Key_1), window_, [this] {
        actions_.showLogsTab(0);
    });
    widgets_.systemLogPageAction = logsMenu->addAction(QIcon(QStringLiteral(":/icons/system-log.svg")), QCoreApplication::translate("MainWindow", "View System &Log"), QKeySequence(Qt::CTRL | Qt::Key_6), window_, [this] {
        actions_.showLogsTab(1);
    });
    logsMenu->addSeparator();
    logsMenu->addAction(QIcon(QStringLiteral(":/icons/clear.svg")), QCoreApplication::translate("MainWindow", "&Clear Live Query Log"), window_, [this] { actions_.onClearLog(); });
    logsMenu->addAction(QIcon(QStringLiteral(":/icons/folder.svg")), QCoreApplication::translate("MainWindow", "&Open Logs & Data Folder..."), window_, [this] { actions_.onOpenLogFolder(); });
    cfgMenu->addSeparator();

    // Service actions under Configuration
#ifdef _WIN32
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/start.svg")), QCoreApplication::translate("MainWindow", "&Install Windows Service"), window_, [this] { actions_.installWindowsService(); });
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), QCoreApplication::translate("MainWindow", "&Uninstall Windows Service"), window_, [this] { actions_.uninstallWindowsService(); });
#else
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/start.svg")), QCoreApplication::translate("MainWindow", "&Enable System Service"), window_, [this] { actions_.enableWindowsServiceAutostart(); });
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/stop.svg")), QCoreApplication::translate("MainWindow", "&Disable System Service"), window_, [this] { actions_.disableWindowsServiceAutostart(); });
#endif
    cfgMenu->addSeparator();

    // Minimize to System Tray under Configuration
    cfgMenu->addAction(QCoreApplication::translate("MainWindow", "&Minimize to System Tray"), window_, [this] {
        actions_.onMinimizeToTray();
    });
}

void WindowChrome::buildHeaderCard(QVBoxLayout* mainLayout) {
    auto* headerCard = new QFrame(window_);
    headerCard->setObjectName(QStringLiteral("headerCard"));
    auto* layout = new QHBoxLayout(headerCard);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(12);

    auto* logoLabel = new QLabel(headerCard);
    logoLabel->setPixmap(QIcon(QStringLiteral(":/icons/9ns-mark.svg")).pixmap(44, 44));
    logoLabel->setToolTip(QCoreApplication::translate("MainWindow", "Encrypted DNS Client & System Protection"));

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(0);
    auto* titleLabel = new QLabel(QStringLiteral("9NS"), headerCard);
    titleLabel->setObjectName(QStringLiteral("brandTitle"));
    auto* subLabel = new QLabel(QStringLiteral("v%1").arg(QString::fromLatin1(NS9_VERSION)), headerCard);
    subLabel->setObjectName(QStringLiteral("brandVersion"));
    titleCol->addWidget(titleLabel);
    titleCol->addWidget(subLabel);

    widgets_.statusBadge = new QLabel(headerCard);
    widgets_.statusBadge->setObjectName(QStringLiteral("engineStatus"));
    widgets_.statusBadge->setTextFormat(Qt::PlainText);
    widgets_.statusBadge->setWordWrap(true);
    widgets_.statusBadge->setAlignment(Qt::AlignCenter);

    widgets_.dirtyLabel = new QLabel(headerCard);
    widgets_.dirtyLabel->setObjectName(QStringLiteral("saveStatus"));
    widgets_.dirtyLabel->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
    widgets_.dirtyLabel->setWordWrap(true);

    layout->addWidget(logoLabel);
    layout->addLayout(titleCol);
    layout->addSpacing(8);
    layout->addWidget(widgets_.statusBadge, 0, Qt::AlignVCenter);
    layout->addWidget(widgets_.dirtyLabel, 1);

    auto* saveBtn = new QPushButton(QIcon(QStringLiteral(":/icons/save.svg")), QCoreApplication::translate("MainWindow", "Save Changes"), headerCard);
    widgets_.saveBtn = saveBtn;
    saveBtn->setCursor(Qt::PointingHandCursor);
    saveBtn->setToolTip(QCoreApplication::translate("MainWindow", "Save the configuration to disk (Ctrl+S)"));
    QObject::connect(saveBtn, &QPushButton::clicked, window_, [this] { actions_.onSaveConfig(); });
    layout->addWidget(saveBtn);

    widgets_.toggleEngineBtn = new QPushButton(headerCard);
    widgets_.toggleEngineBtn->setObjectName(QStringLiteral("engineToggle"));
    widgets_.toggleEngineBtn->setCursor(Qt::PointingHandCursor);
    QObject::connect(widgets_.toggleEngineBtn, &QPushButton::clicked, window_, [this] { actions_.onToggleEngine(); });
    layout->addWidget(widgets_.toggleEngineBtn);

    mainLayout->addWidget(headerCard);
}

void WindowChrome::setConfigState(bool blocked, bool dirty) {
    widgets_.saveBtn->setEnabled(!blocked);
    widgets_.dirtyLabel->setText(blocked ? QCoreApplication::translate("MainWindow", "Configuration blocked")
        : dirty ? QCoreApplication::translate("MainWindow", "Unsaved changes — takes effect on next start")
                : QCoreApplication::translate("MainWindow", "Saved"));
    Theme::setState(widgets_.dirtyLabel, blocked ? "blocked" : dirty ? "dirty" : "saved");
}

void WindowChrome::setCacheAvailable(bool available) {
    widgets_.flushCacheAction->setEnabled(available);
    widgets_.flushCacheBtn->setEnabled(available);
}

void WindowChrome::buildSidebar(QHBoxLayout* body) {
    widgets_.sidebarPanel = new QFrame(window_);
    widgets_.sidebarPanel->setObjectName(QStringLiteral("sidebarPanel"));
    auto* sidebarLayout = new QVBoxLayout(widgets_.sidebarPanel);
    sidebarLayout->setContentsMargins(8, 8, 8, 8);
    sidebarLayout->setSpacing(Theme::spacingSmall());

    widgets_.sidebar = new QListWidget(widgets_.sidebarPanel);
    widgets_.sidebar->setObjectName(QStringLiteral("sidebar"));
    widgets_.sidebar->setMovement(QListView::Static);
    widgets_.sidebar->setSpacing(2);
    widgets_.sidebar->setAccessibleName(QCoreApplication::translate("MainWindow", "Primary navigation"));
    widgets_.sidebar->setIconSize(QSize(20, 20));
    widgets_.sidebar->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebarLayout->addWidget(widgets_.sidebar, 1);

    auto addSidebarEntry = [this](const QString& label, const QIcon& icon, const QString& key) {
        auto* item = new QListWidgetItem(icon, label, widgets_.sidebar);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::AccessibleTextRole, label);
        item->setToolTip(label);
    };
    addSidebarEntry(QCoreApplication::translate("MainWindow", "Logs"), QIcon(QStringLiteral(":/icons/query-log.svg")), QStringLiteral("logs"));
    addSidebarEntry(QCoreApplication::translate("MainWindow", "DNS"), QIcon(QStringLiteral(":/icons/servers.svg")), QStringLiteral("dns"));
    addSidebarEntry(QCoreApplication::translate("MainWindow", "Settings"), QIcon(QStringLiteral(":/icons/settings.svg")), QStringLiteral("settings"));
    auto addTool = [&](const QString& name, const QIcon& icon, const QString& label, const QString& tip) {
        auto* button = new QPushButton(icon, label, widgets_.sidebarPanel);
        button->setObjectName(name);
        button->setToolTip(tip);
        button->setAccessibleName(label);
        button->setAccessibleDescription(tip);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setCursor(Qt::PointingHandCursor);
        sidebarLayout->addWidget(button);
        return button;
    };
    widgets_.personalDnsBtn = addTool(QStringLiteral("personalDnsServers"),
        QIcon(QStringLiteral(":/icons/personal-dns.svg")),
        QCoreApplication::translate("MainWindow", "Personal DNS Servers"),
        QCoreApplication::translate("MainWindow", "Manage Personal DNS Servers"));
    QObject::connect(widgets_.personalDnsBtn, &QPushButton::clicked, window_, [this] { actions_.openPersonalDns(); });
    widgets_.personalDnsBtn->setVisible(false);
    widgets_.dnsCheckerBtn = addTool(QStringLiteral("dnsChecker"),
        QIcon(QStringLiteral(":/icons/dns-checker.svg")),
        QCoreApplication::translate("MainWindow", "DNS Checker"),
        QCoreApplication::translate("MainWindow", "Check DNS records for a domain or URL"));
    QObject::connect(widgets_.dnsCheckerBtn, &QPushButton::clicked, window_, [this] { actions_.openDnsChecker(); });
    widgets_.publicResolversBtn = addTool(QStringLiteral("publicResolvers"), QIcon(QStringLiteral(":/icons/globe.svg")),
        QCoreApplication::translate("MainWindow", "Public Resolvers"),
        QCoreApplication::translate("MainWindow", "Browse & Benchmark Public DNS Resolvers (Ctrl+R)"));
    QObject::connect(widgets_.publicResolversBtn, &QPushButton::clicked, window_, [this] { actions_.openPublicResolversBrowser(); });
    widgets_.flushCacheBtn = addTool(QStringLiteral("flushCache"), widgets_.flushCacheAction->icon(),
        QCoreApplication::translate("MainWindow", "Flush Cache"), QCoreApplication::translate("MainWindow", "Flush DNS Reply Cache"));
    QObject::connect(widgets_.flushCacheBtn, &QPushButton::clicked, widgets_.flushCacheAction, &QAction::trigger);
    sidebarLayout->addSpacing(8);
    widgets_.sidebarToggle = addTool(QStringLiteral("sidebarToggle"), {}, {}, {});
    QObject::connect(widgets_.sidebarToggle, &QPushButton::clicked, window_, [this] {
        setSidebarCollapsed(!widgets_.sidebarCollapsed);
        saveSidebarCollapsed(widgets_.sidebarCollapsed);
    });
    body->addWidget(widgets_.sidebarPanel);
    setSidebarCollapsed(loadSidebarCollapsed());
}

void WindowChrome::setPersonalDnsAvailable(bool available) {
    if (!widgets_.personalDnsBtn) return;
    widgets_.personalDnsBtn->setVisible(available);
    widgets_.personalDnsBtn->setEnabled(available);
    setSidebarCollapsed(widgets_.sidebarCollapsed);
}

void WindowChrome::setSidebarCollapsed(bool collapsed) {
    widgets_.sidebarCollapsed = collapsed;
    Theme::setState(widgets_.sidebar, collapsed ? "icons" : "labels");
    for (int i = 0; i < widgets_.sidebar->count(); ++i) {
        QListWidgetItem* item = widgets_.sidebar->item(i);
        item->setText(collapsed ? QString() : item->data(Qt::AccessibleTextRole).toString());
    }
    const bool pointRight = collapsed != window_->isRightToLeft();
    widgets_.sidebarToggle->setIcon(window_->style()->standardIcon(pointRight ? QStyle::SP_ArrowRight : QStyle::SP_ArrowLeft));
    widgets_.sidebarToggle->setToolTip(collapsed ? QCoreApplication::translate("MainWindow", "Expand sidebar labels")
                                         : QCoreApplication::translate("MainWindow", "Collapse sidebar to icons"));
    widgets_.sidebarToggle->setAccessibleName(collapsed ? QCoreApplication::translate("MainWindow", "Expand sidebar")
                                                : QCoreApplication::translate("MainWindow", "Collapse sidebar"));
    int width = Theme::sidebarWidth();
    for (auto* button : {widgets_.personalDnsBtn, widgets_.dnsCheckerBtn, widgets_.publicResolversBtn,
                          widgets_.flushCacheBtn, widgets_.sidebarToggle}) {
        if (!button) continue;
        button->setText(collapsed ? QString() : button->accessibleName());
        Theme::setState(button, collapsed ? "icons" : "labels");
        if (!button->isHidden() || collapsed) {
            width = qMax(width, button->sizeHint().width() + 20);
        }
    }
    widgets_.sidebarPanel->setFixedWidth(collapsed ? 64 : width);
}


