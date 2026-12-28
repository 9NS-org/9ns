#include "ui/shell/ServiceControl.h"
#include <string>
#include <QCoreApplication>
#include <QMessageBox>
#include <QProcess>
#include <QStringList>
#ifdef _WIN32
#include <windows.h>
#include <QLibrary>
#include "core/platform/WindowsService.h"
#endif
#include "core/platform/Autostart.h"
#include "core/platform/SystemDns.h"

namespace {

void finalizeStatus(ServiceStatus& status, bool linuxStyle) {
    if (!status.queryOk) {
        status.state = ServiceStatus::State::Unavailable;
        status.installed = false;
        status.running = false;
        status.autostartEnabled = false;
        status.stateText = QCoreApplication::translate("MainWindow", "Service unavailable");
        status.startTypeText = QCoreApplication::translate("MainWindow", "Startup policy unavailable");
        status.summary = QCoreApplication::translate("MainWindow", "Service status unavailable: %1").arg(status.error);
        status.footerText = QCoreApplication::translate("MainWindow", "Service: unavailable");
        return;
    }
    if (status.stateText.isEmpty()) status.stateText = QCoreApplication::translate("MainWindow", "Unknown state");
    if (status.startTypeText.isEmpty()) status.startTypeText = QCoreApplication::translate("MainWindow", "Startup policy unavailable");
    if (status.state == ServiceStatus::State::NotInstalled) {
        status.installed = false;
        status.running = false;
        status.autostartEnabled = false;
        status.summary = linuxStyle
            ? QCoreApplication::translate("MainWindow", "9ns.service: %1").arg(status.stateText)
            : QCoreApplication::translate("MainWindow", "Windows service: %1").arg(status.stateText);
        status.footerText = QCoreApplication::translate("MainWindow", "Service: %1").arg(status.stateText);
        return;
    }
    status.installed = true;
    status.summary = linuxStyle
        ? QCoreApplication::translate("MainWindow", "9ns.service: %1 — %2").arg(status.stateText, status.startTypeText)
        : QCoreApplication::translate("MainWindow", "Windows service: %1 — %2").arg(status.stateText, status.startTypeText);
    status.footerText = QCoreApplication::translate("MainWindow", "Service: %1 — %2").arg(status.stateText, status.startTypeText);
}

}

std::vector<InterfaceInfo> ServiceControl::listNetworkInterfaces() {
    return SystemDns::listInterfaces();
}

bool ServiceControl::flushSystemDnsCache() {
#ifdef _WIN32
    wchar_t dir[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    QLibrary dll(QString::fromWCharArray(dir) + QStringLiteral("/dnsapi.dll"));
    using Flush = BOOL (WINAPI*)();
    const auto flush = reinterpret_cast<Flush>(dll.resolve("DnsFlushResolverCache"));
    return flush && flush() != FALSE;
#else
    return true;
#endif
}

bool ServiceControl::setAutostartRegistry(bool enable, QString& error) {
    return ::setAutostartRegistry(enable, error);
}

#ifdef _WIN32
void ServiceControl::installWindowsService() {
    std::string err;
    if (service::installService(err)) {
        QMessageBox::information(parent_, QCoreApplication::translate("MainWindow", "Service Installed"), QCoreApplication::translate("MainWindow", "9NS background service installed successfully."));
    } else {
        ui_.error(QCoreApplication::translate("MainWindow", "Failed to install service: ") + QString::fromStdString(err));
    }
    refreshWindowsServiceStatus();
}

void ServiceControl::uninstallWindowsService() {
    std::string err;
    if (service::uninstallService(err)) {
        QMessageBox::information(parent_, QCoreApplication::translate("MainWindow", "Service Uninstalled"), QCoreApplication::translate("MainWindow", "9NS background service removed."));
    } else {
        ui_.error(QCoreApplication::translate("MainWindow", "Failed to uninstall service: ") + QString::fromStdString(err));
    }
    refreshWindowsServiceStatus();
}
#else
void ServiceControl::installWindowsService() {
    ui_.info(QCoreApplication::translate("MainWindow", "System Service"), QCoreApplication::translate("MainWindow", "The 9NS system service is installed with the package. Use Start Service to run it."));
}

void ServiceControl::uninstallWindowsService() {
    ui_.info(QCoreApplication::translate("MainWindow", "System Service"), QCoreApplication::translate("MainWindow", "The 9NS system service is removed with the package. Use Stop Service to disable it first."));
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
void ServiceControl::startWindowsService() {
    if (ui_.engineRunning()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Stop the desktop DNS engine before starting the background service. Both cannot run simultaneously as they use the same DNS listener port."));
        return;
    }
    std::string error;
    if (!service::startService(service::kServiceName, error))
        ui_.error(QCoreApplication::translate("MainWindow", "Could not start the 9NS service: ") + QString::fromStdString(error));
    else
        ui_.status(QCoreApplication::translate("MainWindow", "9NS service is running."));
    refreshWindowsServiceStatus();
}

void ServiceControl::stopWindowsService() {
    std::string error;
    if (!service::stopService(service::kServiceName, error))
        ui_.error(QCoreApplication::translate("MainWindow", "Could not stop the 9NS service: ") + QString::fromStdString(error));
    else
        ui_.status(QCoreApplication::translate("MainWindow", "9NS service is stopped."));
    refreshWindowsServiceStatus();
}

void ServiceControl::enableWindowsServiceAutostart() {
    std::string error;
    if (!service::setAutomaticStart(service::kServiceName, true, error))
        ui_.error(QCoreApplication::translate("MainWindow", "Could not enable automatic startup: ") + QString::fromStdString(error));
    else
        ui_.status(QCoreApplication::translate("MainWindow", "Windows service will start automatically. Note: The desktop engine cannot run when the service is active."));
    refreshWindowsServiceStatus();
}

void ServiceControl::disableWindowsServiceAutostart() {
    std::string error;
    if (!service::setAutomaticStart(service::kServiceName, false, error))
        ui_.error(QCoreApplication::translate("MainWindow", "Could not disable automatic startup: ") + QString::fromStdString(error));
    else
        ui_.status(QCoreApplication::translate("MainWindow", "Automatic startup disabled; the service remains manually startable."));
    refreshWindowsServiceStatus();
}

bool ServiceControl::queryPlatformStatus(ServiceStatus& status) {
    service::Status native;
    std::string error;
    if (!service::queryStatus(service::kServiceName, native, error)) {
        status.queryOk = false;
        status.error = QString::fromStdString(error);
        return false;
    }
    status.queryOk = true;
    switch (native.state) {
        case service::State::NotInstalled:
            status.state = ServiceStatus::State::NotInstalled;
            status.stateText = QCoreApplication::translate("MainWindow", "Not installed");
            break;
        case service::State::Stopped:
            status.state = ServiceStatus::State::Stopped;
            status.stateText = QCoreApplication::translate("MainWindow", "Stopped");
            break;
        case service::State::StartPending:
            status.state = ServiceStatus::State::Starting;
            status.stateText = QCoreApplication::translate("MainWindow", "Starting");
            break;
        case service::State::Running:
            status.state = ServiceStatus::State::Running;
            status.stateText = QCoreApplication::translate("MainWindow", "Running");
            status.running = true;
            break;
        case service::State::StopPending:
            status.state = ServiceStatus::State::Stopping;
            status.stateText = QCoreApplication::translate("MainWindow", "Stopping");
            break;
        case service::State::Paused:
            status.state = ServiceStatus::State::Paused;
            status.stateText = QCoreApplication::translate("MainWindow", "Paused");
            break;
        default:
            status.state = ServiceStatus::State::Unknown;
            status.stateText = QCoreApplication::translate("MainWindow", "Unknown state");
            break;
    }
    switch (native.startType) {
        case service::StartType::Automatic:
            status.startTypeText = QCoreApplication::translate("MainWindow", "Automatic start (enabled)");
            status.autostartEnabled = true;
            break;
        case service::StartType::Manual:
            status.startTypeText = QCoreApplication::translate("MainWindow", "Manual start (disabled)");
            break;
        case service::StartType::Disabled:
            status.startTypeText = QCoreApplication::translate("MainWindow", "Disabled");
            break;
        case service::StartType::Boot:
            status.startTypeText = QCoreApplication::translate("MainWindow", "Boot start (enabled)");
            status.autostartEnabled = true;
            break;
        case service::StartType::System:
            status.startTypeText = QCoreApplication::translate("MainWindow", "System start (enabled)");
            status.autostartEnabled = true;
            break;
        default:
            status.startTypeText = QCoreApplication::translate("MainWindow", "Startup policy unavailable");
            break;
    }
    return true;
}
#else
void ServiceControl::startWindowsService() {
    if (ui_.engineRunning()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Stop the desktop DNS engine before starting the background service. Both cannot run simultaneously as they use the same DNS listener port."));
        return;
    }
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("start"), QStringLiteral("9ns.service")}, ok);
    if (!ok) ui_.error(QCoreApplication::translate("MainWindow", "Could not start the 9NS service: ") + output);
    else ui_.status(QCoreApplication::translate("MainWindow", "9NS service is running."));
    refreshWindowsServiceStatus();
}

void ServiceControl::stopWindowsService() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("stop"), QStringLiteral("9ns.service")}, ok);
    if (!ok) ui_.error(QCoreApplication::translate("MainWindow", "Could not stop the 9NS service: ") + output);
    else ui_.status(QCoreApplication::translate("MainWindow", "9NS service is stopped."));
    refreshWindowsServiceStatus();
}

void ServiceControl::enableWindowsServiceAutostart() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("enable"), QStringLiteral("9ns.service")}, ok);
    if (!ok) ui_.error(QCoreApplication::translate("MainWindow", "Could not enable automatic startup: ") + output);
    else ui_.status(QCoreApplication::translate("MainWindow", "9NS service will start automatically at boot. Note: The desktop engine cannot run when the service is active."));
    refreshWindowsServiceStatus();
}

void ServiceControl::disableWindowsServiceAutostart() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("disable"), QStringLiteral("9ns.service")}, ok);
    if (!ok) ui_.error(QCoreApplication::translate("MainWindow", "Could not disable automatic startup: ") + output);
    else ui_.status(QCoreApplication::translate("MainWindow", "Automatic startup disabled; the service remains manually startable."));
    refreshWindowsServiceStatus();
}

bool ServiceControl::queryPlatformStatus(ServiceStatus& status) {
    bool activeOk = false;
    const QString active = runSystemctl({QStringLiteral("is-active"), QStringLiteral("9ns.service")}, activeOk);
    bool enabledOk = false;
    const QString enabled = runSystemctl({QStringLiteral("is-enabled"), QStringLiteral("9ns.service")}, enabledOk);
    if (active.isEmpty() && enabled.isEmpty()) {
        status.queryOk = false;
        status.error = QCoreApplication::translate("MainWindow", "systemctl could not query 9ns.service");
        return false;
    }
    status.queryOk = true;
    const QString activeState = active.trimmed().toLower();
    const QString startup = enabled.trimmed().toLower();
    if (startup == QStringLiteral("not-found")) {
        status.state = ServiceStatus::State::NotInstalled;
        status.stateText = QCoreApplication::translate("MainWindow", "Not installed");
        return true;
    }
    if (activeState == QStringLiteral("active")) {
        status.state = ServiceStatus::State::Running;
        status.stateText = QCoreApplication::translate("MainWindow", "Running");
        status.running = true;
    } else if (activeState == QStringLiteral("activating") || activeState == QStringLiteral("reloading")) {
        status.state = ServiceStatus::State::Starting;
        status.stateText = QCoreApplication::translate("MainWindow", "Starting");
    } else if (activeState == QStringLiteral("deactivating")) {
        status.state = ServiceStatus::State::Stopping;
        status.stateText = QCoreApplication::translate("MainWindow", "Stopping");
    } else if (activeState == QStringLiteral("inactive")) {
        status.state = ServiceStatus::State::Stopped;
        status.stateText = QCoreApplication::translate("MainWindow", "Stopped");
    } else if (activeState == QStringLiteral("failed")) {
        status.state = ServiceStatus::State::Unknown;
        status.stateText = QCoreApplication::translate("MainWindow", "Failed");
    } else {
        status.state = ServiceStatus::State::Unknown;
        status.stateText = active.isEmpty() ? QCoreApplication::translate("MainWindow", "Unknown state") : active;
    }
    if (startup == QStringLiteral("enabled") || startup == QStringLiteral("enabled-runtime") ||
        startup == QStringLiteral("static") || startup == QStringLiteral("indirect") ||
        startup == QStringLiteral("generated") || startup == QStringLiteral("alias") ||
        startup == QStringLiteral("linked") || startup == QStringLiteral("linked-runtime")) {
        status.startTypeText = QCoreApplication::translate("MainWindow", "Automatic start (enabled)");
        status.autostartEnabled = true;
    } else if (startup == QStringLiteral("disabled") || startup == QStringLiteral("masked") ||
               startup == QStringLiteral("masked-runtime") || startup == QStringLiteral("disabled-runtime")) {
        status.startTypeText = QCoreApplication::translate("MainWindow", "Disabled");
    } else {
        status.startTypeText = startup.isEmpty() ? QCoreApplication::translate("MainWindow", "Startup policy unavailable") : startup;
    }
    return true;
}
#endif

void ServiceControl::refreshWindowsServiceStatus() {
    ServiceStatus status;
    queryPlatformStatus(status);
#ifdef _WIN32
    finalizeStatus(status, false);
#else
    finalizeStatus(status, true);
#endif
    publishStatus(std::move(status));
}

void ServiceControl::publishStatus(ServiceStatus status) {
    status_ = std::move(status);
    if (ui_.serviceStatus) ui_.serviceStatus(status_);
}
