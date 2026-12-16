// Linux desktop integration
#ifndef _WIN32
#pragma once

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>
#include <QStringList>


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

inline QStringList serviceArgs(const QString& action) {
    const QStringList allowed = {QStringLiteral("start"),   QStringLiteral("stop"),
                                 QStringLiteral("enable"),  QStringLiteral("disable"),
                                 QStringLiteral("is-active"), QStringLiteral("is-enabled")};
    if (!allowed.contains(action)) return {};
    return {action, QStringLiteral("9ns.service")};
}

#endif
