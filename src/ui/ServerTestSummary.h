#pragma once
#include <QCoreApplication>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

inline QString summarizeTestResults(const QVector<QPair<QString, bool>>& results) {
    int passed = 0;
    QStringList failed;
    for (const auto& [name, ok] : results) {
        if (ok) ++passed;
        else failed << name;
    }
    QString summary = QCoreApplication::translate("MainWindow", "Tested %1: %2 passed, %3 failed")
                          .arg(results.size())
                          .arg(passed)
                          .arg(results.size() - passed);
    if (!failed.isEmpty()) {
        summary += QStringLiteral(" (") + failed.join(QStringLiteral(", ")) + QLatin1Char(')');
    }
    return summary;
}
