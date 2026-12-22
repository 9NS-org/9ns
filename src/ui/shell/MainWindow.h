#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <QCloseEvent>
#include <QHash>
#include <QMainWindow>
#include <QSet>
#include <QString>
#include "core/config/Config.h"
#include "core/resolver/Engine.h"
#include "core/shared/Logger.h"
#include "ui/models/ConfigSession.h"
#include "ui/models/QueryLogModel.h"
#include "ui/models/ResolverJobs.h"
#include "ui/shell/TrayLifecycle.h"
class ConfigLoadSave;
class ForwardProxyStatusWidget;
class QAction;
class QLabel;
class QListWidget;
class QPushButton;
class QueryLogFilterProxyModel;
class QStackedWidget;
class QSystemTrayIcon;
class QTabWidget;
class QTimer;
class QVBoxLayout;
class ServiceControl;
class StatusPresenter;
class WindowChrome;
class QueryLogPage;
class RulesPage;
class ServersPoolsPage;
class SettingsPage;
class SystemLogPage;
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(Logger& logger, Engine& engine, std::filesystem::path configPath, QWidget* parent = nullptr);
    ~MainWindow() override;

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

signals:
    void logReceived(const QString& line);
    void eventReceived(const ResolveEvent& ev);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onToggleEngine();
    void onSaveConfig();
    void onReloadConfig();
    void onFlushCache();
    void onClearLog();
    void onTrayActivated(int reason);
    void appendLog(const QString& line);
    void onEventHandled(const ResolveEvent& ev);
    void onSessionChanged();
    void addUpstream();
    void editUpstreamById(const QString& id);
    void deleteUpstreams(const QStringList& ids);
    void testUpstreams(const QStringList& ids);
    void addPool();
    void editPoolById(const QString& id);
    void deletePools(const QStringList& ids);
    void addRule();
    void editRule();
    void deleteRule();
    void moveRule(int row, int delta);
    void runFirstStartWizard();
    void installWindowsService();
    void uninstallWindowsService();
    void startWindowsService();
    void stopWindowsService();
    void enableWindowsServiceAutostart();
    void disableWindowsServiceAutostart();
    void refreshWindowsServiceStatus();
    void addDomainToRuleFromLog(const QString& domain);
    void blockDomainFromLog(const QString& domain);
    void bypassDomainFromLog(const QString& domain);
    void updateForwardProxyStatus();
    void updateFooterMetrics();
    void openPublicResolversBrowser();
    void onImportConfig();
    void onExportConfig();
    void onOpenLogFolder();
    void onAbout();
    void quitApp();

private:
    void buildMenuBar();
    void buildUi();
    void buildHeaderCard(QVBoxLayout* mainLayout);
    void wirePages();
    void setupTrayIcon();
    void setSidebarCollapsed(bool collapsed);
    void navigateToForm(int sidebarRow);
    void loadConfigFile();
    void populate();
    void refreshUpstreams();
    void refreshPools();
    void refreshDefaultTargetCombo();
    void refreshRules();
    Config settingsFromUi() const;
    bool openLog();
    void updateState();
    void showError(const QString& message);
    void showPlainInfo(const QString& title, const QString& message);
    void showStatus(const QString& message);
    bool guardWrites();
    bool confirmDiscardDraft(const QString& reason);
    bool confirmReplacement(const QString& reason);
    void applyRuntimeConfig(const Config& config);
    void rebuildErrorBanner();
    bool commitEditedUpstream(const UpstreamConfig& server, int row);
    bool commitEditedPool(const PoolConfig& pool, int row);
    std::vector<TrayLifecycle::RuleItem> trayRuleItems();
    void selectRuleFromTray(int row);
    Config& draft() { return session_.draft(); }
    const Config& draft() const { return session_.draft(); }
    Logger& logger_;
    Engine& engine_;
    std::filesystem::path configPath_;
    ConfigSession session_;
    Config runtimeConfig_;
    std::unique_ptr<ConfigLoadSave> config_;
    std::unique_ptr<ServiceControl> service_;
    std::unique_ptr<StatusPresenter> status_;
    std::unique_ptr<TrayLifecycle> tray_;
    std::unique_ptr<WindowChrome> chrome_;
    QListWidget* sidebar_ = nullptr;
    QWidget* sidebarPanel_ = nullptr;
    QPushButton* sidebarToggle_ = nullptr;
    bool sidebarCollapsed_ = false;
    QStackedWidget* stack_ = nullptr;
    QAction* queryLogPageAction_ = nullptr;
    QAction* systemLogPageAction_ = nullptr;
    QLabel* headerStatusBadge_ = nullptr;
    QLabel* headerDirtyLabel_ = nullptr;
    QPushButton* toggleEngineBtn_ = nullptr;
    QPushButton* flushCacheBtn_ = nullptr;
    QPushButton* publicResolversBtn_ = nullptr;
    QWidget* errorBanner_ = nullptr;
    QLabel* errorBannerLabel_ = nullptr;
    bool quitting_ = false;
    QTabWidget* logsTabs_ = nullptr;
    QueryLogPage* queryLogPage_ = nullptr;
    ServersPoolsPage* serversPoolsPage_ = nullptr;
    RulesPage* rulesPage_ = nullptr;
    SettingsPage* settingsPage_ = nullptr;
    SystemLogPage* systemLogPage_ = nullptr;
    QueryLogModel* queryLogModel_ = nullptr;
    QueryLogFilterProxyModel* queryFilterProxy_ = nullptr;
    ResolverJobs* resolverJobs_ = nullptr;
    PingRequestTracker pingRequests_;
    QSet<QString> bulkTestPending_;
    QHash<QString, bool> bulkTestResults_;
    QTimer* metricsTimer_ = nullptr;
};
