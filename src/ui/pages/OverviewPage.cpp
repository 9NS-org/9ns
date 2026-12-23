#include "ui/pages/OverviewPage.h"

#include <QGroupBox>
#include <QHeaderView>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/theme/Theme.h"
#include "ui/widgets/HelpButton.h"
#include "ui/widgets/QueryMetricsStrip.h"

OverviewPage::OverviewPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal());
    root->setSpacing(Theme::spacingNormal());

    metrics_ = new QueryMetricsStrip(this);
    root->addWidget(metrics_);

    auto* latencyBox = new QGroupBox(tr("Upstream Latency (last tested)"), this);
    auto* latencyLayout = new QVBoxLayout(latencyBox);
    latencyLayout->addWidget(new HelpButton(tr("Double-click a server to measure its response time."), latencyBox),
                             0, Qt::AlignTrailing);
    upstreamTable_ = new QTableWidget(0, 4, latencyBox);
    upstreamTable_->setHorizontalHeaderLabels({tr("Server"), tr("Protocol"), tr("Address"), tr("Latency")});
    upstreamTable_->horizontalHeader()->setStretchLastSection(true);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    upstreamTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    upstreamTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    upstreamTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    upstreamTable_->setAccessibleName(tr("Upstream latency table"));
    connect(upstreamTable_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        emit testUpstreamRequested(row);
    });
    latencyLayout->addWidget(upstreamTable_);
    root->addWidget(latencyBox, 1);
}

void OverviewPage::setMetrics(quint64 totalQueries, quint64 blockedQueries, double qps, double hitRatePercent) {
    metrics_->setMetrics(totalQueries, blockedQueries, qps, hitRatePercent);
}

void OverviewPage::setUpstreamCount(int count) {
    upstreamTable_->setRowCount(count);
}

void OverviewPage::setUpstreamRow(int row, const QString& name, const QString& type, const QString& address) {
    upstreamTable_->setItem(row, 0, new QTableWidgetItem(name));
    upstreamTable_->setItem(row, 1, new QTableWidgetItem(type));
    upstreamTable_->setItem(row, 2, new QTableWidgetItem(address));
    if (!upstreamTable_->item(row, 3)) {
        upstreamTable_->setItem(row, 3, new QTableWidgetItem(tr("Not tested")));
    }
}

void OverviewPage::setLatency(int row, LatencyState state, const QString& detail) {
    QString text;
    QColor color;
    switch (state) {
        case LatencyState::NotTested:
            text = tr("Not tested");
            color = Theme::textMuted();
            break;
        case LatencyState::Testing:
            text = tr("Testing…");
            color = Theme::warning();
            break;
        case LatencyState::Success:
            text = detail.isEmpty() ? tr("Success") : tr("Success — %1").arg(detail);
            color = Theme::success();
            break;
        case LatencyState::Failure:
            text = detail.isEmpty() ? tr("Failure") : tr("Failure — %1").arg(detail);
            color = Theme::danger();
            break;
    }
    auto* item = new QTableWidgetItem(text);
    item->setForeground(color);
    upstreamTable_->setItem(row, 3, item);
}

void OverviewPage::clearLatency() {
    for (int row = 0; row < upstreamTable_->rowCount(); ++row) {
        setLatency(row, LatencyState::NotTested, QString());
    }
}
