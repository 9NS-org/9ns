#pragma once
#include <QFrame>

class QLabel;
class QueryMetricsStrip final : public QFrame {
public:
    explicit QueryMetricsStrip(QWidget* parent = nullptr);
    void setMetrics(quint64 total, quint64 blocked, double queriesPerSecond, double hitRatePercent);
private:
    QLabel* total_;
    QLabel* blocked_;
    QLabel* rate_;
    QLabel* hitRate_;
};
