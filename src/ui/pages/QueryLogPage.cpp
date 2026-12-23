#include "ui/pages/QueryLogPage.h"

#include "ui/dialogs/QueryDetailsDialog.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStackedLayout>
#include <QTableView>
#include <QVBoxLayout>

#include "ui/models/QueryLogFilterProxyModel.h"
#include "ui/models/QueryLogModel.h"
#include "ui/models/QueryLogSettings.h"
#include "ui/theme/Theme.h"
#include "ui/widgets/HelpButton.h"
#include "ui/widgets/QueryMetricsStrip.h"

QueryLogPage::QueryLogPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 12, 0, 0);
    root->setSpacing(12);
    metrics_ = new QueryMetricsStrip(this);
    root->addWidget(metrics_);

    auto* filters = new QHBoxLayout();
    auto* searchLabel = new QLabel(tr("&Domain:"), this);
    searchEdit_ = new QLineEdit(this);
    searchEdit_->setPlaceholderText(tr("Filter by domain substring"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setObjectName(QStringLiteral("querySearch"));
    searchEdit_->addAction(QIcon(QStringLiteral(":/icons/query-log.svg")), QLineEdit::LeadingPosition);
    searchEdit_->setAccessibleName(tr("Domain search"));
    searchLabel->setBuddy(searchEdit_);
    connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString& pattern) {
        emit searchChanged(pattern);
        updateEmptyState();
    });

    auto* statusLabel = new QLabel(tr("&Status:"), this);
    statusFilter_ = new QComboBox(this);
    statusFilter_->setAccessibleName(tr("Status filter"));
    statusFilter_->addItem(tr("All"), QString());
    statusFilter_->addItem(tr("Resolved"), QStringLiteral("Resolved"));
    statusFilter_->addItem(tr("Cached"), QStringLiteral("Cached"));
    statusFilter_->addItem(tr("Blocked"), QStringLiteral("Blocked"));
    statusFilter_->addItem(tr("Local"), QStringLiteral("Local"));
    statusFilter_->addItem(tr("Error"), QStringLiteral("Error"));
    statusFilter_->addItem(tr("Bogus"), QStringLiteral("Bogus"));
    statusLabel->setBuddy(statusFilter_);
    connect(statusFilter_, &QComboBox::currentIndexChanged, this, [this] {
        emit statusFilterChanged(statusFilter_->currentData().toString());
        updateEmptyState();
    });

    clearButton_ = new QPushButton(QIcon(QStringLiteral(":/icons/clear.svg")), tr("Clear Log"), this);
    clearButton_->setObjectName(QStringLiteral("clearQueryLog"));
    connect(clearButton_, &QPushButton::clicked, this, &QueryLogPage::clearRequested);

    filters->addWidget(searchLabel);
    filters->addWidget(searchEdit_, 1);
    filters->addWidget(statusLabel);
    filters->addWidget(statusFilter_);
    filters->addSpacing(Theme::spacingSmall());
    filters->addWidget(clearButton_);
    filters->addWidget(new HelpButton(tr("Filter by domain or status. Double-click a query to inspect it."), this));
    root->addLayout(filters);

    tableView_ = new QTableView(this);
    tableView_->setObjectName(QStringLiteral("queryTable"));
    tableView_->verticalHeader()->hide();
    tableView_->verticalHeader()->setDefaultSectionSize(32);
    tableView_->setShowGrid(false);
    tableView_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView_->setSelectionMode(QAbstractItemView::SingleSelection);
    tableView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tableView_->setAlternatingRowColors(true);
    tableView_->setWordWrap(false);
    tableView_->setAccessibleName(tr("Query log"));
    auto* header = tableView_->horizontalHeader();
    header->setStretchLastSection(false);
    header->setMinimumSectionSize(76);
    header->setDefaultAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    connect(tableView_, &QTableView::activated, this, &QueryLogPage::inspectIndex);

    // Context actions operate on the snapshot taken when the menu opens, so
    // incoming rows or eviction cannot retarget them.
    tableView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tableView_, &QTableView::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex proxyIndex = tableView_->indexAt(pos);
        if (!proxyIndex.isValid() || !proxy_) {
            return;
        }
        const QModelIndex srcIndex = proxy_->mapToSource(proxyIndex);
        const auto* source = qobject_cast<QueryLogModel*>(proxy_->sourceModel());
        const auto snapshot = source ? source->snapshot(srcIndex.row()) : std::nullopt;
        if (!snapshot) return;
        const ResolveEvent entry = *snapshot;
        const QString domain = QString::fromStdString(entry.queryName);

        QMenu menu(this);
        menu.addAction(tr("Inspect Query Details…"), this, [this, entry] {
            emit inspectRequested(entry);
        });
        menu.addAction(tr("Add to current saved rule"), this, [this, domain] {
            emit addToCurrentRuleRequested(domain);
            emit addToRuleRequested(domain);
        });
        menu.addSeparator();
        menu.addAction(tr("Block Domain (*.%1)").arg(domain), this, [this, domain] {
            emit blockDomainRequested(domain);
        });
        menu.addAction(tr("Bypass Domain (*.%1)").arg(domain), this, [this, domain] {
            emit bypassDomainRequested(domain);
        });
        menu.addSeparator();
        menu.addAction(tr("Copy Domain Name"), this, [domain] {
            QGuiApplication::clipboard()->setText(domain);
        });
        menu.exec(tableView_->viewport()->mapToGlobal(pos));
    });

    emptyState_ = buildEmptyState();
    contentStack_ = new QStackedLayout();
    contentStack_->addWidget(emptyState_);
    contentStack_->addWidget(tableView_);
    root->addLayout(contentStack_, 1);
    updateEmptyState();
}

QWidget* QueryLogPage::buildEmptyState() {
    auto* panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("queryEmptyState"));
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(24, 16, 24, 16);
    layout->setSpacing(10);
    layout->addStretch();
    auto* artwork = new QLabel(panel);
    artwork->setPixmap(QIcon(QStringLiteral(":/icons/query-idle.svg")).pixmap(200, 96));
    layout->addWidget(artwork, 0, Qt::AlignHCenter);
    emptyLabel_ = new QLabel(panel);
    emptyHint_ = new QLabel(panel);
    emptyLabel_->setObjectName(QStringLiteral("queryEmptyTitle"));
    emptyHint_->setObjectName(QStringLiteral("queryEmptyHint"));
    for (auto* label : {emptyLabel_, emptyHint_}) {
        label->setTextFormat(Qt::PlainText);
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        layout->addWidget(label);
    }
    resetFilters_ = new QPushButton(tr("Reset filters"), panel);
    resetFilters_->setObjectName(QStringLiteral("resetQueryFilters"));
    connect(resetFilters_, &QPushButton::clicked, this, [this] {
        searchEdit_->clear();
        statusFilter_->setCurrentIndex(0);
        focusSearch();
    });
    layout->addWidget(resetFilters_, 0, Qt::AlignHCenter);
    layout->addStretch();
    return panel;
}

void QueryLogPage::setModels(QAbstractItemModel* source, QSortFilterProxyModel* proxy) {
    if (proxy_) disconnect(proxy_, nullptr, this, nullptr);
    if (source_) disconnect(source_, nullptr, this, nullptr);
    source_ = source;
    proxy_ = proxy;
    if (proxy_) {
        proxy_->setSourceModel(source);
        // The proxy chooses typed time/latency comparisons by column. A single
        // metric sort role would incorrectly sort every clicked column by time.
        proxy_->setSortRole(Qt::DisplayRole);
        connect(proxy_, &QAbstractItemModel::rowsInserted, this, &QueryLogPage::updateEmptyState);
        connect(proxy_, &QAbstractItemModel::rowsRemoved, this, &QueryLogPage::updateEmptyState);
        connect(proxy_, &QAbstractItemModel::modelReset, this, &QueryLogPage::updateEmptyState);
        connect(proxy_, &QAbstractItemModel::layoutChanged, this, &QueryLogPage::updateEmptyState);
    }
    tableView_->setModel(proxy_);
    const QueryLogSettings settings = loadQueryLogSettings();
    {
        const QSignalBlocker block(statusFilter_);
        const int index = statusFilter_->findData(settings.statusFilter);
        statusFilter_->setCurrentIndex(index >= 0 ? index : 0);
    }
    if (proxy_) {
        if (auto* filter = qobject_cast<QueryLogFilterProxyModel*>(proxy_))
            filter->setStatusFilter(settings.statusFilter);
    }
    if (source_) {
        // A filtered-out arrival changes history without inserting a proxy row.
        connect(source_, &QAbstractItemModel::rowsInserted, this, &QueryLogPage::updateEmptyState);
        connect(source_, &QAbstractItemModel::rowsRemoved, this, &QueryLogPage::updateEmptyState);
        connect(source_, &QAbstractItemModel::modelReset, this, &QueryLogPage::updateEmptyState);
    }
    const bool hasColumns = proxy_ && proxy_->columnCount() >= QueryLogModel::ColCount;
    tableView_->setSortingEnabled(hasColumns);
    if (hasColumns) {
        // Per-column modes only take effect once the header has model sections.
        auto* header = tableView_->horizontalHeader();
        header->setSectionResizeMode(QueryLogModel::ColDomain, QHeaderView::Stretch);
        header->setSectionResizeMode(QueryLogModel::ColTime, QHeaderView::ResizeToContents);
        header->setSectionResizeMode(QueryLogModel::ColLatency, QHeaderView::ResizeToContents);
        header->resizeSection(QueryLogModel::ColType, header->minimumSectionSize());
        tableView_->sortByColumn(QueryLogModel::ColTime, Qt::DescendingOrder);
    }
    updateEmptyState();
}

void QueryLogPage::inspectIndex(const QModelIndex& index) {
    if (!proxy_ || !index.isValid()) return;
    const auto* source = qobject_cast<QueryLogModel*>(proxy_->sourceModel());
    const auto snapshot = source ? source->snapshot(proxy_->mapToSource(index).row()) : std::nullopt;
    if (snapshot) emit inspectRequested(*snapshot);
}

void QueryLogPage::updateEmptyState() {
    if (logDisplayEnabled_ && proxy_ && proxy_->rowCount() > 0) {
        contentStack_->setCurrentWidget(tableView_);
        return;
    }
    const bool filtered = logDisplayEnabled_ && proxy_ && source_ && source_->rowCount() > 0;
    if (!logDisplayEnabled_) {
        emptyLabel_->setText(tr("Query log display is disabled in Settings."));
    } else if (filtered) {
        emptyLabel_->setText(tr("No queries match the current filters."));
    } else {
        emptyLabel_->setText(tr("No queries recorded yet."));
    }
    resetFilters_->setVisible(filtered);
    emptyHint_->setVisible(logDisplayEnabled_ && !filtered && !emptyHint_->text().isEmpty());
    contentStack_->setCurrentWidget(emptyState_);
}

void QueryLogPage::focusSearch() {
    searchEdit_->setFocus();
    searchEdit_->selectAll();
}

int QueryLogPage::selectedSourceRow() const {
    if (!proxy_) {
        return -1;
    }
    const QModelIndexList selected = tableView_->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        return -1;
    }
    return proxy_->mapToSource(selected.first()).row();
}

void QueryLogPage::setEmptyHint(const QString& hint) {
    emptyHint_->setText(hint);
    updateEmptyState();
}

void QueryLogPage::runInspectDialog(const ResolveEvent& event) {
    QueryDetailsDialog dlg(event, this);
    dlg.exec();
}

void QueryLogPage::setLogDisplayEnabled(bool enabled) {
    logDisplayEnabled_ = enabled;
    searchEdit_->setEnabled(enabled);
    statusFilter_->setEnabled(enabled);
    updateEmptyState();
}
