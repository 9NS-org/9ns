#pragma once
#include <functional>
#include <utility>

class QAction;
class QLabel;
class QListWidget;
class QPushButton;
class QVBoxLayout;
class QHBoxLayout;
class QWidget;
class QMainWindow;

class WindowChrome {
public:
    struct Actions {
        std::function<void()> onSaveConfig;
        std::function<void()> onImportConfig;
        std::function<void()> onExportConfig;
        std::function<void()> onAbout;
        std::function<void()> onReloadConfig;
        std::function<void()> quitApp;
        std::function<void()> onFlushCache;
        std::function<void()> openPublicResolversBrowser;
        std::function<void()> openPersonalDns;
        std::function<void()> openDnsChecker;
        std::function<void()> runFirstStartWizard;
        std::function<void()> addUpstream;
        std::function<void()> addPool;
        std::function<void()> addRule;
        std::function<void()> onClearLog;
        std::function<void()> onOpenLogFolder;
        std::function<void()> installWindowsService;
        std::function<void()> uninstallWindowsService;
        std::function<void()> enableWindowsServiceAutostart;
        std::function<void()> disableWindowsServiceAutostart;
        std::function<void()> onToggleEngine;
        std::function<void()> onMinimizeToTray;
        std::function<void(int)> showLogsTab;
    };

    struct Widgets {
        QWidget* sidebarPanel = nullptr;
        QListWidget* sidebar = nullptr;
        QPushButton* sidebarToggle = nullptr;
        QAction* queryLogPageAction = nullptr;
        QAction* systemLogPageAction = nullptr;
        QAction* flushCacheAction = nullptr;
        QLabel* statusBadge = nullptr;
        QLabel* dirtyLabel = nullptr;
        QPushButton* saveBtn = nullptr;
        QPushButton* toggleEngineBtn = nullptr;
        QPushButton* flushCacheBtn = nullptr;
        QPushButton* publicResolversBtn = nullptr;
        QPushButton* personalDnsBtn = nullptr;
        QPushButton* dnsCheckerBtn = nullptr;
        bool sidebarCollapsed = false;
    };

    WindowChrome(QMainWindow* window, Actions actions)
        : window_(window), actions_(std::move(actions)) {}

    void buildMenuBar();
    void buildHeaderCard(QVBoxLayout* mainLayout);
    void buildSidebar(QHBoxLayout* body);
    void setConfigState(bool blocked, bool dirty);
    void setCacheAvailable(bool available);
    void setPersonalDnsAvailable(bool available);

    Widgets& widgets() { return widgets_; }
    QAction* queryLogPageAction() const { return widgets_.queryLogPageAction; }
    QAction* systemLogPageAction() const { return widgets_.systemLogPageAction; }

private:
    void setSidebarCollapsed(bool collapsed);
    QMainWindow* window_;
    Actions actions_;
    Widgets widgets_;
};
