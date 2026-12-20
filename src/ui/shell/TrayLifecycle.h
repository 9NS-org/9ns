#pragma once
#include <functional>
#include <utility>
#include <QObject>
#include <QSystemTrayIcon>

class QSystemTrayIcon;
class QWidget;

class TrayLifecycle : public QObject {
    Q_OBJECT
public:
    struct Actions {
        std::function<void()> onToggleEngine;
        std::function<void()> onFlushCache;
        std::function<void()> onQuit;
    };

    TrayLifecycle(QWidget* window, Actions actions, QObject* parent = nullptr);

    void setup();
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
};
