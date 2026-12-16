#include "ui/pages/ServersPoolsPage.h"

#include <QCoreApplication>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/Theme.h"

namespace {
int sourceRow(QTableWidget* table) {
    const auto rows = table->selectionModel()->selectedRows();
    return rows.size() == 1 ? rows.front().data(Qt::UserRole).toInt() : -1;
}

int visualRow(QTableWidget* table, int source) {
    for (int i = 0; i < table->rowCount(); ++i) {
        auto* name = table->item(i, 0);
        if (name && name->data(Qt::UserRole).toInt() == source) return i;
    }
    return -1;
}

QSet<QString> beginRows(QTableWidget* table) {
    QSet<QString> selected;
    for (const auto& index : table->selectionModel()->selectedRows()) selected.insert(index.data().toString());
    table->setSortingEnabled(false);
    table->setRowCount(0);
    return selected;
}

void finishRows(QTableWidget* table, const QSet<QString>& selected) {
    for (int i = 0; i < table->rowCount(); ++i) {
        auto* name = table->item(i, 0);
        name->setData(Qt::UserRole, i);
        name->setCheckState(Qt::Unchecked);
        name->setFlags(name->flags() & ~Qt::ItemIsUserCheckable);
    }
    table->setSortingEnabled(true);
    for (int i = 0; i < table->rowCount(); ++i) {
        if (selected.contains(table->item(i, 0)->text()))
            table->selectionModel()->select(table->model()->index(i, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}
class PortItem final : public QTableWidgetItem {
public:
    PortItem(int port, const QString& label) : QTableWidgetItem(label), port_(port) {}
    bool operator<(const QTableWidgetItem& other) const override {
        return port_ < static_cast<const PortItem&>(other).port_;
    }
private:
    int port_;
};
class RoutingTable final : public QTableWidget {
public:
    RoutingTable(int rows, int columns, QWidget* parent) : QTableWidget(rows, columns, parent) {
        connect(selectionModel(), &QItemSelectionModel::selectionChanged, this,
                [this](const QItemSelection& added, const QItemSelection& removed) {
            auto sync = [this](const QItemSelection& ranges) {
                for (const auto& range : ranges) {
                    for (int r = range.top(); r <= range.bottom(); ++r) {
                        if (auto* name = item(r, 0))
                            name->setCheckState(selectionModel()->isRowSelected(r, QModelIndex()) ? Qt::Checked : Qt::Unchecked);
                    }
                }
            };
            sync(removed);
            sync(added);
        });
    }

private:
    bool indicator(QMouseEvent* event) const {
        const auto index = indexAt(event->position().toPoint());
        if (event->button() != Qt::LeftButton || !index.isValid() || index.column() != 0) return false;
        QStyleOptionViewItem opt;
        initViewItemOption(&opt);
        opt.rect = visualRect(index);
        opt.features |= QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
        return style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, this)
            .contains(event->position().toPoint());
    }

    void toggle(const QModelIndex& index) {
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        selectionModel()->select(index, QItemSelectionModel::Toggle | QItemSelectionModel::Rows);
    }

    void mousePressEvent(QMouseEvent* event) override {
        checking_ = indicator(event);
        if (checking_) toggle(indexAt(event->position().toPoint()));
        else QTableWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (checking_) {
            checking_ = false;
            return;
        }
        QTableWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (indicator(event)) {
            checking_ = true;
            return;
        }
        QTableWidget::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Space && event->modifiers() == Qt::NoModifier && currentIndex().isValid()) {
            toggle(currentIndex());
            return;
        }
        QTableWidget::keyPressEvent(event);
    }

    bool checking_ = false;
};

}  // namespace

ServersPoolsPage::ServersPoolsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal());
    root->setSpacing(Theme::spacingNormal());

    // Default target
    auto* targetRow = new QHBoxLayout();
    auto* targetLabel = new QLabel(tr("Default &target:"), this);
    defaultTargetCombo_ = new QComboBox(this);
    defaultTargetCombo_->setAccessibleName(tr("Default upstream or pool"));
    targetLabel->setBuddy(defaultTargetCombo_);
    connect(defaultTargetCombo_, &QComboBox::currentIndexChanged, this, [this] {
        emit defaultTargetChanged(defaultTargetCombo_->currentData().toString());
    });
    targetRow->addWidget(targetLabel);
    targetRow->addWidget(defaultTargetCombo_, 1);
    targetRow->addStretch(2);
    root->addLayout(targetRow);

    // Upstreams
    auto* upstreamBox = new QGroupBox(tr("Upstream Servers"), this);
    auto* upstreamLayout = new QVBoxLayout(upstreamBox);
    upstreamTable_ = new RoutingTable(0, 5, upstreamBox);
    upstreamTable_->setHorizontalHeaderLabels({tr("Name"), tr("Protocol"), tr("Address"), tr("Port"), tr("Status")});
    upstreamTable_->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    upstreamTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    upstreamTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    upstreamTable_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    upstreamTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    upstreamTable_->setAccessibleName(tr("Upstream servers"));
    connect(upstreamTable_, &QTableWidget::itemSelectionChanged, this, &ServersPoolsPage::updateActionState);
    connect(upstreamTable_, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        if (selectedUpstreamRow() >= 0) emit editUpstreamRequested(selectedUpstreamRow());
    });
    upstreamLayout->addWidget(upstreamTable_);

    auto* upstreamActions = new QHBoxLayout();
    auto* addUpstreamButton = new QPushButton(tr("Add Server…"), upstreamBox);
    connect(addUpstreamButton, &QPushButton::clicked, this, &ServersPoolsPage::addUpstreamRequested);
    editUpstreamButton_ = new QPushButton(tr("Edit…"), upstreamBox);
    connect(editUpstreamButton_, &QPushButton::clicked, this, [this] {
        emit editUpstreamRequested(selectedUpstreamRow());
    });
    deleteUpstreamButton_ = new QPushButton(tr("Delete"), upstreamBox);
    connect(deleteUpstreamButton_, &QPushButton::clicked, this, [this] {
        emit deleteUpstreamRequested(selectedUpstreamRow());
    });
    testUpstreamButton_ = new QPushButton(tr("Test"), upstreamBox);
    connect(testUpstreamButton_, &QPushButton::clicked, this, [this] {
        emit testUpstreamRequested(selectedUpstreamRow());
    });
    auto* resolversButton = new QPushButton(tr("Public Resolvers…"), upstreamBox);
    connect(resolversButton, &QPushButton::clicked, this, &ServersPoolsPage::openPublicResolversRequested);
    upstreamActions->addWidget(addUpstreamButton);
    upstreamActions->addWidget(editUpstreamButton_);
    upstreamActions->addWidget(deleteUpstreamButton_);
    upstreamActions->addSpacing(Theme::spacingLarge());
    upstreamActions->addWidget(testUpstreamButton_);
    upstreamActions->addStretch(1);
    upstreamActions->addWidget(resolversButton);
    upstreamLayout->addLayout(upstreamActions);
    root->addWidget(upstreamBox, 3);

    // Pools
    auto* poolBox = new QGroupBox(tr("Server Pools"), this);
    auto* poolLayout = new QVBoxLayout(poolBox);
    poolTable_ = new RoutingTable(0, 3, poolBox);
    poolTable_->setHorizontalHeaderLabels({tr("Name"), tr("Strategy"), tr("Members")});
    poolTable_->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    poolTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    poolTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    poolTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    poolTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    poolTable_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    poolTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    poolTable_->setAccessibleName(tr("Server pools"));
    connect(poolTable_, &QTableWidget::itemSelectionChanged, this, &ServersPoolsPage::updateActionState);
    connect(poolTable_, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        if (selectedPoolRow() >= 0) emit editPoolRequested(selectedPoolRow());
    });
    poolLayout->addWidget(poolTable_);

    auto* poolActions = new QHBoxLayout();
    auto* addPoolButton = new QPushButton(tr("Add Pool…"), poolBox);
    connect(addPoolButton, &QPushButton::clicked, this, &ServersPoolsPage::addPoolRequested);
    editPoolButton_ = new QPushButton(tr("Edit…"), poolBox);
    connect(editPoolButton_, &QPushButton::clicked, this, [this] {
        emit editPoolRequested(selectedPoolRow());
    });
    deletePoolButton_ = new QPushButton(tr("Delete"), poolBox);
    connect(deletePoolButton_, &QPushButton::clicked, this, [this] {
        emit deletePoolRequested(selectedPoolRow());
    });
    poolActions->addWidget(addPoolButton);
    poolActions->addWidget(editPoolButton_);
    poolActions->addWidget(deletePoolButton_);
    poolActions->addStretch(1);
    poolLayout->addLayout(poolActions);
    root->addWidget(poolBox, 2);

    updateActionState();
}

void ServersPoolsPage::setUpstreams(const std::vector<UpstreamConfig>& upstreams) {
    const QSignalBlocker block(upstreamTable_);
    const auto selected = beginRows(upstreamTable_);
    upstreamTable_->setRowCount(static_cast<int>(upstreams.size()));
    for (int i = 0; i < static_cast<int>(upstreams.size()); ++i) {
        const UpstreamConfig& up = upstreams[static_cast<size_t>(i)];
        upstreamTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(up.name)));
        upstreamTable_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(up.type)));
        upstreamTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(up.address)));
        upstreamTable_->setItem(i, 3, new PortItem(up.port, up.port != 0 ? QString::number(up.port) : tr("Default")));
        upstreamTable_->setItem(
            i, 4, new QTableWidgetItem(QCoreApplication::translate("OverviewPage", "Not tested")));
    }
    finishRows(upstreamTable_, selected);
    updateActionState();
}

void ServersPoolsPage::setPools(const std::vector<PoolConfig>& pools) {
    const QSignalBlocker block(poolTable_);
    const auto selected = beginRows(poolTable_);
    poolTable_->setRowCount(static_cast<int>(pools.size()));
    for (int i = 0; i < static_cast<int>(pools.size()); ++i) {
        const PoolConfig& p = pools[static_cast<size_t>(i)];
        poolTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(p.name)));
        QString strategy = QString::fromStdString(p.strategy);
        if (p.strategy == "failover")
            strategy = QCoreApplication::translate("PoolDialog", "Failover (Priority order)");
        else if (p.strategy == "round_robin")
            strategy = QCoreApplication::translate("PoolDialog", "Round Robin (Balanced load)");
        else if (p.strategy == "fastest")
            strategy = QCoreApplication::translate("PoolDialog", "Fastest (Lowest latency)");
        else if (p.strategy == "random")
            strategy = QCoreApplication::translate("PoolDialog", "Random");
        poolTable_->setItem(i, 1, new QTableWidgetItem(strategy));
        QStringList members;
        for (const auto& s : p.servers) members << QString::fromStdString(s);
        poolTable_->setItem(i, 2, new QTableWidgetItem(members.join(QStringLiteral(", "))));
    }
    finishRows(poolTable_, selected);
    updateActionState();
}

void ServersPoolsPage::setDefaultTargets(const QList<QPair<QString, QString>>& targets, const std::string& current) {
    const QSignalBlocker blocker(defaultTargetCombo_);
    defaultTargetCombo_->clear();
    for (const auto& target : targets) {
        defaultTargetCombo_->addItem(target.first, target.second);
    }
    const int index = defaultTargetCombo_->findData(QString::fromStdString(current));
    if (index >= 0) {
        defaultTargetCombo_->setCurrentIndex(index);
    }
}

std::string ServersPoolsPage::defaultTarget() const {
    return defaultTargetCombo_->currentData().toString().toStdString();
}

int ServersPoolsPage::selectedUpstreamRow() const {
    return sourceRow(upstreamTable_);
}

int ServersPoolsPage::selectedPoolRow() const {
    return sourceRow(poolTable_);
}

void ServersPoolsPage::selectUpstreamRow(int row) {
    row = visualRow(upstreamTable_, row);
    if (row >= 0 && row < upstreamTable_->rowCount()) {
        const auto index = upstreamTable_->model()->index(row, 0);
        upstreamTable_->selectionModel()->select(
            index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        upstreamTable_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    }
}

void ServersPoolsPage::setUpstreamStatus(int row, const QString& text, bool isFailure) {
    row = visualRow(upstreamTable_, row);
    if (row < 0 || row >= upstreamTable_->rowCount()) return;
    auto* item = new QTableWidgetItem(text);
    item->setForeground(isFailure ? Theme::danger() : Theme::success());
    upstreamTable_->setItem(row, 4, item);
}

void ServersPoolsPage::updateActionState() {
    const int upRow = selectedUpstreamRow();
    const bool hasUpstream = upRow >= 0;
    editUpstreamButton_->setEnabled(hasUpstream);
    deleteUpstreamButton_->setEnabled(hasUpstream);
    testUpstreamButton_->setEnabled(hasUpstream);

    const int poolRow = selectedPoolRow();
    const bool hasPool = poolRow >= 0;
    editPoolButton_->setEnabled(hasPool);
    deletePoolButton_->setEnabled(hasPool);
}
