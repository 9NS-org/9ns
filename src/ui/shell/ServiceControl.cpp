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
#include "core/platform/SystemDns.h"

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

#ifdef _WIN32
bool ServiceControl::setAutostartRegistry(bool enable, QString& error) {
    HKEY hKey = nullptr;
    const wchar_t* subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subkey, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        error = QCoreApplication::translate("MainWindow", "cannot open the Run registry key (error %1)").arg(GetLastError());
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
        ok = (status == ERROR_SUCCESS) || (status == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    if (!ok) {
        error = QCoreApplication::translate("MainWindow", "cannot update the Run registry key (error %1)").arg(GetLastError());
    }
    return ok;
}
#endif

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
        ui_.error(QCoreApplication::translate("MainWindow", "Stop the desktop DNS engine before starting the background service; both use the same DNS listener."));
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
        ui_.status(QCoreApplication::translate("MainWindow", "9NS service will start automatically with Windows."));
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

void ServiceControl::refreshWindowsServiceStatus() {
    service::Status status;
    std::string error;
    if (!service::queryStatus(service::kServiceName, status, error)) {
        ui_.serviceStatus(QCoreApplication::translate("MainWindow", "Service status unavailable: %1").arg(QString::fromStdString(error)));
        return;
    }
    QString state;
    switch (status.state) {
        case service::State::NotInstalled: state = QCoreApplication::translate("MainWindow", "Not installed"); break;
        case service::State::Stopped: state = QCoreApplication::translate("MainWindow", "Stopped"); break;
        case service::State::StartPending: state = QCoreApplication::translate("MainWindow", "Starting"); break;
        case service::State::Running: state = QCoreApplication::translate("MainWindow", "Running"); break;
        case service::State::StopPending: state = QCoreApplication::translate("MainWindow", "Stopping"); break;
        case service::State::Paused: state = QCoreApplication::translate("MainWindow", "Paused"); break;
        default: state = QCoreApplication::translate("MainWindow", "Unknown state"); break;
    }
    QString startup;
    switch (status.startType) {
        case service::StartType::Automatic: startup = QCoreApplication::translate("MainWindow", "Automatic start"); break;
        case service::StartType::Manual: startup = QCoreApplication::translate("MainWindow", "Manual start"); break;
        case service::StartType::Disabled: startup = QCoreApplication::translate("MainWindow", "Disabled"); break;
        case service::StartType::Boot: startup = QCoreApplication::translate("MainWindow", "Boot start"); break;
        case service::StartType::System: startup = QCoreApplication::translate("MainWindow", "System start"); break;
        default: startup = QCoreApplication::translate("MainWindow", "Startup policy unavailable"); break;
    }
    ui_.serviceStatus(QCoreApplication::translate("MainWindow", "Windows service: %1 — %2").arg(state, startup));
}
#else
void ServiceControl::startWindowsService() {
    if (ui_.engineRunning()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Stop the desktop DNS engine before starting the system service; both use the same DNS listener."));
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
    else ui_.status(QCoreApplication::translate("MainWindow", "9NS service will start automatically at boot."));
    refreshWindowsServiceStatus();
}

void ServiceControl::disableWindowsServiceAutostart() {
    bool ok = false;
    const QString output = runSystemctl({QStringLiteral("disable"), QStringLiteral("9ns.service")}, ok);
    if (!ok) ui_.error(QCoreApplication::translate("MainWindow", "Could not disable automatic startup: ") + output);
    else ui_.status(QCoreApplication::translate("MainWindow", "Automatic startup disabled; the service remains manually startable."));
    refreshWindowsServiceStatus();
}

void ServiceControl::refreshWindowsServiceStatus() {
    bool active = false;
    const QString state = runSystemctl({QStringLiteral("is-active"), QStringLiteral("9ns.service")}, active);
    bool enabled = false;
    const QString startup = runSystemctl({QStringLiteral("is-enabled"), QStringLiteral("9ns.service")}, enabled);
    ui_.serviceStatus(QCoreApplication::translate("MainWindow", "9ns.service: %1 — %2").arg(
        state.isEmpty() ? QCoreApplication::translate("MainWindow", "unknown") : state, startup.isEmpty() ? QCoreApplication::translate("MainWindow", "unknown") : startup));
}
#endif
