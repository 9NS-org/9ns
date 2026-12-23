#include "ui/widgets/QueryMetricsStrip.h"
#include "ui/widgets/HelpButton.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

QueryMetricsStrip::QueryMetricsStrip(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("queryMetrics"));
    setAccessibleName(QCoreApplication::translate("OverviewPage", "Current Metrics"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(8, 12, 8, 12);
    row->setSpacing(0);
    const auto addMetric = [this, row](const QString& name, const QString& caption) {
        if (row->count()) {
            auto* divider = new QFrame(this);
            divider->setFrameShape(QFrame::VLine);
            divider->setObjectName(QStringLiteral("metricDivider"));
            row->addWidget(divider);
        }
        auto* column = new QVBoxLayout();
        column->setContentsMargins(16, 0, 16, 0);
        column->setSpacing(2);
        auto* title = new QLabel(caption, this);
        title->setObjectName(QStringLiteral("metricCaption"));
        title->setWordWrap(true);
        auto* value = new QLabel(this);
        const auto alignment = Qt::AlignAbsolute | Qt::AlignVCenter | (isRightToLeft() ? Qt::AlignRight : Qt::AlignLeft);
        title->setAlignment(alignment);
        value->setAlignment(alignment);
        value->setObjectName(name);
        value->setAccessibleName(caption);
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        column->addWidget(title);
        column->addWidget(value);
        row->addLayout(column, 1);
        return value;
    };
    total_ = addMetric(QStringLiteral("totalQueries"), QCoreApplication::translate("OverviewPage", "Total Queries"));
    blocked_ = addMetric(QStringLiteral("blockedQueries"), QCoreApplication::translate("OverviewPage", "Blocked"));
    rate_ = addMetric(QStringLiteral("queryRate"), QCoreApplication::translate("OverviewPage", "Queries / s"));
    hitRate_ = addMetric(QStringLiteral("cacheHitRate"), QCoreApplication::translate("OverviewPage", "Cache Hit Rate"));
    row->addWidget(new HelpButton(QCoreApplication::translate("OverviewPage",
        "The cache hit rate shows how often a cache lookup finds an answer."), this));
    setMetrics(0, 0, 0, 0);
}

void QueryMetricsStrip::setMetrics(quint64 total, quint64 blocked, double queriesPerSecond, double hitRatePercent) {
    total_->setText(QString::number(total));
    blocked_->setText(QString::number(blocked));
    rate_->setText(QString::number(queriesPerSecond));
    hitRate_->setText(QString::number(hitRatePercent, 'f', 1) + QStringLiteral("%"));
}
