#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QString>
class QWidget;
struct InterfaceInfo;
class ServiceControl {
public:
    struct Ui {
        std::function<void(const QString& title, const QString& message)> info;
        std::function<void(const QString& message)> error;
        std::function<void(const QString& message)> status;
        std::function<void(const QString& text)> serviceStatus;
        std::function<bool()> engineRunning;
    };
    ServiceControl(Ui ui, QWidget* parent) : ui_(std::move(ui)), parent_(parent) {}
    static bool setAutostartRegistry(bool enable, QString& error);
    static bool flushSystemDnsCache();
    static std::vector<InterfaceInfo> listNetworkInterfaces();

    void installWindowsService();
    void uninstallWindowsService();
    void startWindowsService();
    void stopWindowsService();
    void enableWindowsServiceAutostart();
    void disableWindowsServiceAutostart();
    void refreshWindowsServiceStatus();

private:
    Ui ui_;
    QWidget* parent_;
};
