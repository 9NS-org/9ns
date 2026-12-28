#include "ui/widgets/LatencyTable.h"
#include <QCoreApplication>
#include <QTextDocument>
#include <Qt>
#include "ui/theme/Theme.h"

QString literalToolTip(const QString& text) {
    return QStringLiteral("<qt>%1</qt>").arg(Qt::convertFromPlainText(text));
}

bool LatencyTableWidgetItem::operator<(const QTableWidgetItem& other) const {
    bool thisIsLatency = false;
    bool otherIsLatency = false;
    const qlonglong thisLatency =
        text().section(QLatin1Char(' '), 0, 0).toLongLong(&thisIsLatency);
    const qlonglong otherLatency =
        other.text().section(QLatin1Char(' '), 0, 0).toLongLong(&otherIsLatency);
    if (thisIsLatency != otherIsLatency) return thisIsLatency;
    if (thisIsLatency) return thisLatency < otherLatency;
    return QTableWidgetItem::operator<(other);
}

LatencyStyle latencyStyle(uint32_t rttMs) {
    if (rttMs < 50) {
        return {QColor(0, 102, 51), QColor(220, 252, 231), QCoreApplication::translate("LatencyTable", "<50 ms")};
    }
    if (rttMs < 150) {
        return {QColor(146, 64, 14), QColor(254, 243, 199), QCoreApplication::translate("LatencyTable", "50–149 ms")};
    }
    return {Theme::danger(), QColor(254, 226, 226), QCoreApplication::translate("LatencyTable", "≥150 ms")};
}
