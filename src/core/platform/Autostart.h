#pragma once

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>

#ifdef _WIN32
#include <windows.h>
#include <QCoreApplication>
#include <string>
inline bool setAutostartRegistry(bool enable, QString& error) {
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
#else
inline bool setAutostartRegistry(bool enabled, QString& error) {
    const QString directory =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart");
    const QString path = directory + QStringLiteral("/9ns.desktop");
    const QByteArray entry =
        "[Desktop Entry]\nType=Application\nName=9NS\nExec=9ns\nIcon=9ns\nX-GNOME-Autostart-enabled=true\n";

    QFile existing(path);
    if (existing.exists()) {
        if (!existing.open(QIODevice::ReadOnly) || existing.readAll() != entry) {
            error = QObject::tr("The autostart file was not created by 9NS.");
            return false;
        }
        existing.close();
        if (enabled || existing.remove()) return true;
        error = existing.errorString();
        return false;
    }
    if (!enabled) return true;

    QSaveFile file(path);
    if (QDir().mkpath(directory) && file.open(QIODevice::WriteOnly) && file.write(entry) == entry.size() &&
        file.commit()) {
        return true;
    }
    error = file.errorString();
    return false;
}
#endif
