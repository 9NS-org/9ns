#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QObject>
#include <QString>
#include <QSystemTrayIcon>

class QMenu;
class QSystemTrayIcon;
class QWidget;

class TrayLifecycle : public QObject {
    Q_OBJECT
public:
    struct RuleItem {
        QString name;
        int row = -1;
        bool selected = false;
    };

    struct Actions {
        std::function<void()> onToggleEngine;
        std::function<void()> onFlushCache;
        std::function<void()> onQuit;
        std::function<std::vector<RuleItem>()> listRules;
        std::function<void(int row)> onSelectRule;
    };

    TrayLifecycle(QWidget* window, Actions actions, QObject* parent = nullptr);

    void setup();
    void refreshRuleMenu();
    void setRunning(bool running, unsigned short port);
    bool isVisible() const { return trayIcon_ && trayIcon_->isVisible(); }
    void showMessage(const QString& title, const QString& message,
                     QSystemTrayIcon::MessageIcon icon, int milliseconds) {
        if (trayIcon_) trayIcon_->showMessage(title, message, icon, milliseconds);
    }

public slots:
    void showNormal();
    void onActivated(int reason);
    void onToggleEngine();
    void onFlushCache();
    void onQuit();

private:
    QWidget* window_;
    Actions actions_;
    QSystemTrayIcon* trayIcon_ = nullptr;
    QMenu* menu_ = nullptr;
    QMenu* ruleMenu_ = nullptr;
};
