#pragma once
#include <cstdint>
#include <QColor>
#include <QString>
#include <QTableWidgetItem>
QString literalToolTip(const QString& text);
class LatencyTableWidgetItem final : public QTableWidgetItem {
public:
    LatencyTableWidgetItem() { setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable); }
    explicit LatencyTableWidgetItem(const QString& text) : QTableWidgetItem(text) {
        setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }

    bool operator<(const QTableWidgetItem& other) const override;
};

struct LatencyStyle {
    QColor foreground;
    QColor background;
    QString range;
};

LatencyStyle latencyStyle(uint32_t rttMs);
