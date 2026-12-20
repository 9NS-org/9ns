#pragma once

#include <QSettings>
#include <QString>

struct QueryLogSettings {
    bool enabled = true;
    QString statusFilter;
};

inline QSettings queryLogSettingsStore() {
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("9NS"),
                     QStringLiteral("9NS"));
}

inline QueryLogSettings loadQueryLogSettings() {
    QueryLogSettings out;
    const QSettings settings = queryLogSettingsStore();
    out.enabled = settings.value(QStringLiteral("queryLog/enabled"), true).toBool();
    out.statusFilter = settings.value(QStringLiteral("queryLog/statusFilter")).toString();
    return out;
}

inline void saveQueryLogSettings(const QueryLogSettings& in) {
    QSettings settings = queryLogSettingsStore();
    settings.setValue(QStringLiteral("queryLog/enabled"), in.enabled);
    settings.setValue(QStringLiteral("queryLog/statusFilter"), in.statusFilter);
}
