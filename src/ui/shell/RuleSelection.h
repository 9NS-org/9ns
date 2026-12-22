#pragma once
#include <QCoreApplication>
#include <QSettings>
#include <QString>
#include "core/config/Config.h"

namespace ruleSelection {

inline QString readSelectedRuleName() {
    const QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                             QStringLiteral("9NS"), QStringLiteral("9NS"));
    return settings.value(QStringLiteral("ui/selectedRule")).toString();
}

inline void writeSelectedRuleName(const QString& name) {
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                       QStringLiteral("9NS"), QStringLiteral("9NS"));
    settings.setValue(QStringLiteral("ui/selectedRule"), name);
}

inline QString displayName(const RuleConfig& rule, int row) {
    if (!rule.name.empty()) return QString::fromStdString(rule.name);
    if (!rule.pattern.empty()) return QString::fromStdString(rule.pattern);
    return QStringLiteral("%1 %2").arg(QCoreApplication::translate("MainWindow", "Rule")).arg(row + 1);
}

}
