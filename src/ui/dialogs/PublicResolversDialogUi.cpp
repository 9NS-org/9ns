#include "ui/dialogs/PublicResolversDialog.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QByteArray>
#include <QFont>
#include <QFormLayout>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QRunnable>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

#include "ui/widgets/Donate.h"
#include "ui/widgets/HelpButton.h"
#include "ui/theme/Theme.h"
#include "ui/widgets/LatencyTable.h"
#include "web/PublicResolverCatalog.h"
#include "web/PublicResolverImport.h"
#include "ui/models/ResolverJobs.h"

namespace {

QString qstr(const std::string& s) {
    return QString::fromStdString(s);
}

}  // namespace
void PublicResolversDialog::buildUi() {
    setWindowTitle(tr("Public Resolvers & Relays Browser"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/9ns-mark.svg")));
    resize(980, 640);
    auto* mainLayout = new QVBoxLayout(this);
    auto* bannerCard = new QWidget(this);
    bannerCard->setObjectName(QStringLiteral("resolverBanner"));
    bannerCard->setStyleSheet(QStringLiteral("#resolverBanner { background: #f0f4f8; border-radius: 6px; padding: 4px; }"));
    auto* bannerLayout = new QHBoxLayout(bannerCard);

    auto* logoLabel = new QLabel(bannerCard);
    logoLabel->setPixmap(QIcon(QStringLiteral(":/icons/9ns-mark.svg")).pixmap(44, 44));
    logoLabel->setFixedSize(44, 44);

    auto* banner = new QLabel(tr("Public resolvers and relays"), bannerCard);
    banner->setFont(Theme::titleFont());
    banner->setWordWrap(true);
    bannerLayout->addWidget(logoLabel);
    bannerLayout->addWidget(banner, 1);
    const auto guide = QTextDocumentFragment::fromHtml(
        tr("<b>Public DNS Resolvers & Anonymized Relays</b><br>"
           "<span style='color: #555;'>Loaded directly from official repositories: "
           "<code>public-resolvers.md</code> &amp; <code>relays.md</code>. "
           "Click anywhere in a row (or use its checkbox) to select it. Use Ctrl/Shift-click for multiple rows, "
           "then benchmark, import, or create a pool.</span>"));
    bannerLayout->addWidget(new HelpButton(guide.toPlainText(), bannerCard));
    mainLayout->addWidget(bannerCard);
    auto* filterRow = new QHBoxLayout();
    filterRow->addWidget(new QLabel(tr("Search:"), this));
    searchEdit_ = new QLineEdit(this);
    searchEdit_->setPlaceholderText(tr("Search by name, location or description..."));
    searchEdit_->setClearButtonEnabled(true);
    connect(searchEdit_, &QLineEdit::textChanged, this, &PublicResolversDialog::onFilterChanged);
    filterRow->addWidget(searchEdit_, 2);

    filterRow->addWidget(new QLabel(tr("Protocol:"), this));
    protocolCombo_ = new QComboBox(this);
    protocolCombo_->setObjectName(QStringLiteral("protocolFilter"));
    protocolCombo_->addItem(tr("All Protocols"), QString());
    for (const auto protocol : {DnsStamp::Protocol::DoH, DnsStamp::Protocol::DnsCrypt,
                               DnsStamp::Protocol::AnonymizedRelay, DnsStamp::Protocol::DoQ,
                               DnsStamp::Protocol::Odoh, DnsStamp::Protocol::OdohRelay}) {
        const QString label = QString::fromLatin1(resolvers::protocolName(protocol));
        protocolCombo_->addItem(label, label);
    }
    connect(protocolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PublicResolversDialog::onFilterChanged);
    filterRow->addWidget(protocolCombo_, 1);

    dnssecCheck_ = new QCheckBox(tr("DNSSEC"), this);
    connect(dnssecCheck_, &QCheckBox::toggled, this, &PublicResolversDialog::onFilterChanged);
    filterRow->addWidget(dnssecCheck_);

    noLogCheck_ = new QCheckBox(tr("No Logs"), this);
    connect(noLogCheck_, &QCheckBox::toggled, this, &PublicResolversDialog::onFilterChanged);
    filterRow->addWidget(noLogCheck_);

    noFilterCheck_ = new QCheckBox(tr("No Filter"), this);
    connect(noFilterCheck_, &QCheckBox::toggled, this, &PublicResolversDialog::onFilterChanged);
    filterRow->addWidget(noFilterCheck_);

    refreshBtn_ = new QPushButton(tr("Refresh from Web"), this);
    connect(refreshBtn_, &QPushButton::clicked, this, &PublicResolversDialog::onRefreshFromWeb);
    filterRow->addWidget(refreshBtn_);
    auto* importFileBtn = new QPushButton(tr("Import from File…"), this);
    importFileBtn->setObjectName(QStringLiteral("importResolverFileButton"));
    connect(importFileBtn, &QPushButton::clicked, this, &PublicResolversDialog::onImportFromFile);
    filterRow->addWidget(importFileBtn);
    mainLayout->addLayout(filterRow);
    table_ = new QTableWidget(this);
    table_->setObjectName(QStringLiteral("resolversTable"));
    table_->setColumnCount(7);
    table_->setHorizontalHeaderLabels({
        tr("Name"), tr("Protocol"), tr("DNSSEC"), tr("No Logs"), tr("No Filter"), tr("Latency"), tr("Description")
    });
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    table_->horizontalHeader()->setSortIndicator(5, Qt::AscendingOrder);
    table_->horizontalHeaderItem(5)->setToolTip(tr(
        "<qt><span style='color:#006633'>●</span> &lt;50 ms&nbsp;&nbsp;"
        "<span style='color:#92400E'>●</span> 50–149 ms&nbsp;&nbsp;"
        "<span style='color:%1'>●</span> ≥150 ms</qt>").arg(Theme::danger().name()));
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);
    table_->setAccessibleName(tr("Public resolvers and relays"));
    table_->setAccessibleDescription(
        tr("Each complete row is selectable. Use Ctrl or Shift with clicks to select multiple rows; the name checkbox mirrors selection."));
    table_->setStyleSheet(QStringLiteral(
        "QTableWidget::item:hover { background-color: #edf4fa; }"
        "QTableWidget::indicator:checked { image: url(:/icons/resolver-checked.svg); }"
        "QTableWidget::item:selected { background-color: #cfe6f7; color: #17324d; }"));
    table_->setSortingEnabled(false);
    connect(table_, &QTableWidget::itemSelectionChanged, this, &PublicResolversDialog::onSelectionChanged);
    connect(table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() != 0) return;
        const auto command = item->checkState() == Qt::Checked ? QItemSelectionModel::Select
                                                               : QItemSelectionModel::Deselect;
        table_->selectionModel()->select(table_->indexFromItem(item), command | QItemSelectionModel::Rows);
    });
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex index = table_->indexAt(pos);
        if (!index.isValid()) return;
        auto* clicked = table_->item(index.row(), 0);
        if (!clicked) return;
        if (!clicked->isSelected()) {
            table_->clearSelection();
            table_->selectRow(index.row());
        }
        const auto indices = selectedItemIndices();
        if (indices.empty()) return;
        QMenu menu(this);
        menu.setObjectName(QStringLiteral("resolverContextMenu"));
        QAction* pingAction = menu.addAction(tr("Test Latency (Ping)"));
        QAction* copyStampAction = menu.addAction(tr("Copy Stamp"));
        copyStampAction->setEnabled(indices.size() == 1);
        menu.addSeparator();
        QAction* addAction = menu.addAction(tr("Add to My Servers"));
        QAction* poolAction = menu.addAction(tr("Create Pool from Selection..."));
        poolAction->setEnabled(indices.size() >= 2);
        QAction* chosen = menu.exec(table_->viewport()->mapToGlobal(pos));
        if (chosen == pingAction) {
            onPingSelected();
        } else if (chosen == copyStampAction) {
            onCopyStamp();
        } else if (chosen == addAction) {
            onAddSelectedToServers();
        } else if (chosen == poolAction) {
            onCreatePoolFromSelected();
        }
    });
    mainLayout->addWidget(table_);
    progressBar_ = new QProgressBar(this);
    progressBar_->setVisible(false);
    progressBar_->setTextVisible(true);
    mainLayout->addWidget(progressBar_);
    auto* bottomRow = new QHBoxLayout();
    statusLabel_ = new QLabel(this);
    statusLabel_->setStyleSheet(QStringLiteral("color: #666; font-size: 12px;"));
    bottomRow->addWidget(statusLabel_, 1);

    pingBtn_ = new QPushButton(tr("Test Latency (Ping)"), this);
    pingBtn_->setEnabled(false);
    connect(pingBtn_, &QPushButton::clicked, this, &PublicResolversDialog::onPingSelected);
    bottomRow->addWidget(pingBtn_);

    copyStampBtn_ = new QPushButton(tr("Copy Stamp"), this);
    copyStampBtn_->setEnabled(false);
    connect(copyStampBtn_, &QPushButton::clicked, this, &PublicResolversDialog::onCopyStamp);
    bottomRow->addWidget(copyStampBtn_);

    addServersBtn_ = new QPushButton(tr("Add to My Servers"), this);
    addServersBtn_->setEnabled(false);
    addServersBtn_->setStyleSheet(QStringLiteral("font-weight: bold;"));
    connect(addServersBtn_, &QPushButton::clicked, this, &PublicResolversDialog::onAddSelectedToServers);
    bottomRow->addWidget(addServersBtn_);
    createPoolBtn_ = new QPushButton(tr("Create Pool from Selection..."), this);
    createPoolBtn_->setEnabled(false);
    connect(createPoolBtn_, &QPushButton::clicked, this, &PublicResolversDialog::onCreatePoolFromSelected);
    bottomRow->addWidget(createPoolBtn_);
    auto* donateBtn = new QPushButton(tr("Donate"), this);
    donateBtn->setToolTip(tr("Support 9NS development with a Bitcoin donation"));
    connect(donateBtn, &QPushButton::clicked, this, [this] { Donate::showDialog(this); });
    bottomRow->addWidget(donateBtn);
    auto* closeBtn = new QPushButton(tr("Close"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomRow->addWidget(closeBtn);
    mainLayout->addLayout(bottomRow);
}
