#pragma once
#include <functional>
#include <utility>
#include <vector>
#include <QString>
#include "ui/shell/ServiceStatus.h"
class QWidget;
struct InterfaceInfo;
class ServiceControl {
public:
    struct Ui {
        std::function<void(const QString& title, const QString& message)> info;
        std::function<void(const QString& message)> error;
        std::function<void(const QString& message)> status;
        std::function<void(const ServiceStatus& status)> serviceStatus;
        std::function<bool()> engineRunning;
    };
    ServiceControl(Ui ui, QWidget* parent) : ui_(std::move(ui)), parent_(parent) {}
    static bool setAutostartRegistry(bool enable, QString& error);
    static bool flushSystemDnsCache();
    static std::vector<InterfaceInfo> listNetworkInterfaces();

    const ServiceStatus& status() const { return status_; }
    bool serviceRunning() const { return status_.queryOk && status_.running; }
    bool autostartEnabled() const { return status_.queryOk && status_.autostartEnabled; }

    void installWindowsService();
    void uninstallWindowsService();
    void startWindowsService();
    void stopWindowsService();
    void enableWindowsServiceAutostart();
    void disableWindowsServiceAutostart();
    void refreshWindowsServiceStatus();

private:
    bool queryPlatformStatus(ServiceStatus& status);
    void publishStatus(ServiceStatus status);

    Ui ui_;
    QWidget* parent_;
    ServiceStatus status_;
};
