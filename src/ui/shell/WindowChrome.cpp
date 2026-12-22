#include "ui/shell/WindowChrome.h"
#include <QAction>
#include <QCoreApplication>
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
    cfgMenu->addAction(QIcon(QStringLiteral(":/icons/flush.svg")), QCoreApplication::translate("MainWindow", "&Flush DNS Cache"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), window_, [this] { actions_.onFlushCache(); });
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
    auto* headerCard = new QWidget(window_);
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
    auto* subLabel = new QLabel(QCoreApplication::translate("MainWindow", "Encrypted DNS Client & System Protection"), headerCard);
    subLabel->setStyleSheet(QStringLiteral("color: #64748B; font-size: 11px;"));
    titleCol->addWidget(titleLabel);
    titleCol->addWidget(subLabel);

    widgets_.statusBadge = new QLabel(headerCard);
    widgets_.statusBadge->setAlignment(Qt::AlignCenter);

    widgets_.dirtyLabel = new QLabel(headerCard);
    widgets_.dirtyLabel->setAlignment(Qt::AlignCenter);
    widgets_.dirtyLabel->setStyleSheet(QStringLiteral("color: #64748B; font-size: 11px;"));

    layout->addWidget(logoLabel);
    layout->addLayout(titleCol);
    layout->addSpacing(8);
    layout->addWidget(widgets_.statusBadge);
    layout->addWidget(widgets_.dirtyLabel);
    layout->addStretch(1);

    auto* saveBtn = new QPushButton(QIcon(QStringLiteral(":/icons/save.svg")), QCoreApplication::translate("MainWindow", "Save Changes"), headerCard);
    saveBtn->setToolTip(QCoreApplication::translate("MainWindow", "Save the configuration to disk (Ctrl+S)"));
    QObject::connect(saveBtn, &QPushButton::clicked, window_, [this] { actions_.onSaveConfig(); });
    layout->addWidget(saveBtn);

    widgets_.toggleEngineBtn = new QPushButton(headerCard);
    widgets_.toggleEngineBtn->setCursor(Qt::PointingHandCursor);
    QObject::connect(widgets_.toggleEngineBtn, &QPushButton::clicked, window_, [this] { actions_.onToggleEngine(); });
    layout->addWidget(widgets_.toggleEngineBtn);

    widgets_.flushCacheBtn = new QPushButton(QIcon(QStringLiteral(":/icons/flush.svg")), QCoreApplication::translate("MainWindow", "Flush Cache"), headerCard);
    widgets_.flushCacheBtn->setToolTip(QCoreApplication::translate("MainWindow", "Flush DNS Reply Cache"));
    QObject::connect(widgets_.flushCacheBtn, &QPushButton::clicked, window_, [this] { actions_.onFlushCache(); });
    layout->addWidget(widgets_.flushCacheBtn);

    widgets_.publicResolversBtn = new QPushButton(QIcon(QStringLiteral(":/icons/globe.svg")), QCoreApplication::translate("MainWindow", "Public Resolvers"), headerCard);
    widgets_.publicResolversBtn->setToolTip(QCoreApplication::translate("MainWindow", "Browse & Benchmark Public DNS Resolvers (Ctrl+R)"));
    QObject::connect(widgets_.publicResolversBtn, &QPushButton::clicked, window_, [this] { actions_.openPublicResolversBrowser(); });
    layout->addWidget(widgets_.publicResolversBtn);

    mainLayout->addWidget(headerCard);
}

void WindowChrome::buildSidebar(QHBoxLayout* body) {

    widgets_.sidebarPanel = new QWidget(window_);
    auto* sidebarLayout = new QVBoxLayout(widgets_.sidebarPanel);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(Theme::spacingSmall());

    widgets_.sidebarToggle = new QPushButton(widgets_.sidebarPanel);
    widgets_.sidebarToggle->setObjectName(QStringLiteral("sidebarToggle"));
    widgets_.sidebarToggle->setCursor(Qt::PointingHandCursor);
    widgets_.sidebarToggle->setFocusPolicy(Qt::TabFocus);
    QObject::connect(widgets_.sidebarToggle, &QPushButton::clicked, window_, [this] {
        setSidebarCollapsed(!widgets_.sidebarCollapsed);
    });
    sidebarLayout->addWidget(widgets_.sidebarToggle);

    widgets_.sidebar = new QListWidget(widgets_.sidebarPanel);
    widgets_.sidebar->setObjectName(QStringLiteral("sidebar"));
    widgets_.sidebar->setMovement(QListView::Static);
    widgets_.sidebar->setSpacing(2);
    widgets_.sidebar->setAccessibleName(QCoreApplication::translate("MainWindow", "Primary navigation"));
    const auto sidebarStyle = [](bool collapsed) {
        return QStringLiteral(
            "#sidebar {"
            "  background-color: #FFFFFF;"
            "  border: 1px solid #E2E8F0;"
            "  border-radius: 8px;"
            "  padding: %1;"
            "}"
            "#sidebar:focus { border: 2px solid palette(highlight); }"
            "#sidebar::item {"
            "  padding: %2;"
            "  border-radius: 6px;"
            "  color: #334155;"
            "  margin: 1px 2px;"
            "}"
            "#sidebar::item:hover { background-color: #F1F5F9; }"
            "#sidebar::item:selected {"
            "  background-color: #0D9488;"
            "  color: #FFFFFF;"
            "  font-weight: bold;"
            "}")
            .arg(collapsed ? QStringLiteral("6px 2px") : QStringLiteral("6px"))
            .arg(collapsed ? QStringLiteral("10px 0px") : QStringLiteral("10px 12px"));
    };
    widgets_.sidebar->setProperty("expandedStyle", sidebarStyle(false));
    widgets_.sidebar->setProperty("collapsedStyle", sidebarStyle(true));
    widgets_.sidebar->setStyleSheet(Theme::isHighContrast() ? QString() : sidebarStyle(false));
    sidebarLayout->addWidget(widgets_.sidebar, 1);

    auto addSidebarEntry = [this](const QString& label, const QIcon& icon, const QString& key) {
        auto* item = new QListWidgetItem(icon, label, widgets_.sidebar);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, label);
        item->setToolTip(label);
        item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    };
    addSidebarEntry(QCoreApplication::translate("MainWindow", "Logs"), QIcon(QStringLiteral(":/icons/query-log.svg")), QStringLiteral("logs"));
    addSidebarEntry(QCoreApplication::translate("MainWindow", "DNS"), QIcon(QStringLiteral(":/icons/servers.svg")), QStringLiteral("dns"));
    addSidebarEntry(QCoreApplication::translate("MainWindow", "Settings"), QIcon(QStringLiteral(":/icons/settings.svg")), QStringLiteral("settings"));
    body->addWidget(widgets_.sidebarPanel);
}

void WindowChrome::setSidebarCollapsed(bool collapsed) {
    widgets_.sidebarCollapsed = collapsed;
    const int width = collapsed ? 56 : Theme::sidebarWidth();
    widgets_.sidebarPanel->setFixedWidth(width);
    widgets_.sidebar->setFixedWidth(width);
    for (int i = 0; i < widgets_.sidebar->count(); ++i) {
        QListWidgetItem* item = widgets_.sidebar->item(i);
        const QString label = item->data(Qt::UserRole + 1).toString();
        item->setText(collapsed ? QString() : label);
        item->setToolTip(label);
        item->setTextAlignment(collapsed ? (Qt::AlignHCenter | Qt::AlignVCenter)
                                         : (Qt::AlignLeft | Qt::AlignVCenter));
    }
    if (!Theme::isHighContrast()) {
        widgets_.sidebar->setStyleSheet(widgets_.sidebar->property(collapsed ? "collapsedStyle" : "expandedStyle").toString());
    }
    widgets_.sidebar->setIconSize(collapsed ? QSize(24, 24) : QSize(16, 16));
    widgets_.sidebarToggle->setText(collapsed ? QStringLiteral("\u00bb") : QStringLiteral("\u00ab"));
    widgets_.sidebarToggle->setFixedWidth(width);
    widgets_.sidebarToggle->setToolTip(collapsed ? QCoreApplication::translate("MainWindow", "Expand sidebar labels")
                                         : QCoreApplication::translate("MainWindow", "Collapse sidebar to icons"));
    widgets_.sidebarToggle->setAccessibleName(collapsed ? QCoreApplication::translate("MainWindow", "Expand sidebar")
                                                : QCoreApplication::translate("MainWindow", "Collapse sidebar"));
    saveSidebarCollapsed(collapsed);
}


