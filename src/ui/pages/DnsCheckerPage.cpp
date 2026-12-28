#include "ui/pages/DnsCheckerPage.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QTableWidget>
#include <QVBoxLayout>
#include <limits>

#include "ui/models/DnsCheckerCsv.h"
#include "ui/theme/Theme.h"

namespace {

constexpr int kStatusRowRole = Qt::UserRole + 1;

class NumericTableItem final : public QTableWidgetItem {
public:
    NumericTableItem(const QString& text, qulonglong value) : QTableWidgetItem(text) {
        setData(Qt::UserRole, value);
    }

    bool operator<(const QTableWidgetItem& other) const override {
        return data(Qt::UserRole).toULongLong() < other.data(Qt::UserRole).toULongLong();
    }
};

}  // namespace

DnsCheckerPage::DnsCheckerPage(QWidget* parent) : QWidget(parent) {
    checker_ = new DnsChecker(this);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(),
                              Theme::spacingNormal(), Theme::spacingNormal());
    root->setSpacing(Theme::spacingNormal());

    auto* inputRow = new QHBoxLayout();
    inputRow->setSpacing(Theme::spacingSmall());
    input_ = new QLineEdit(this);
    input_->setObjectName(QStringLiteral("dnsCheckerInput"));
    input_->setAccessibleName(tr("URL or domain"));
    input_->setPlaceholderText(QStringLiteral("https://example.com/path or example.com"));
    input_->setClearButtonEnabled(true);
    checkButton_ = new QPushButton(tr("Check"), this);
    checkButton_->setObjectName(QStringLiteral("dnsCheckerCheckButton"));
    checkButton_->setDefault(true);
    checkButton_->setCursor(Qt::PointingHandCursor);
    exportButton_ = new QPushButton(tr("Export CSV"), this);
    exportButton_->setObjectName(QStringLiteral("dnsCheckerExportButton"));
    exportButton_->setCursor(Qt::PointingHandCursor);
    exportButton_->setEnabled(false);
    inputRow->addWidget(input_, 1);
    inputRow->addWidget(checkButton_);
    inputRow->addWidget(exportButton_);
    root->addLayout(inputRow);

    auto* infoRow = new QHBoxLayout();
    infoRow->setSpacing(Theme::spacingLarge());
    hostLabel_ = new QLabel(this);
    hostLabel_->setObjectName(QStringLiteral("dnsCheckerHost"));
    hostLabel_->setTextFormat(Qt::PlainText);
    resolverLabel_ = new QLabel(this);
    resolverLabel_->setObjectName(QStringLiteral("dnsCheckerResolver"));
    resolverLabel_->setTextFormat(Qt::PlainText);
    progressLabel_ = new QLabel(this);
    progressLabel_->setObjectName(QStringLiteral("dnsCheckerProgress"));
    progressLabel_->setTextFormat(Qt::PlainText);
    infoRow->addWidget(hostLabel_);
    infoRow->addWidget(resolverLabel_);
    infoRow->addWidget(progressLabel_, 1);
    root->addLayout(infoRow);

    messageLabel_ = new QLabel(this);
    messageLabel_->setObjectName(QStringLiteral("dnsCheckerMessage"));
    messageLabel_->setTextFormat(Qt::PlainText);
    messageLabel_->setWordWrap(true);
    messageLabel_->setVisible(false);
    root->addWidget(messageLabel_);

    table_ = new QTableWidget(0, 4, this);
    table_->setObjectName(QStringLiteral("dnsCheckerResults"));
    table_->setAccessibleName(tr("DNS checker results"));
    table_->setHorizontalHeaderLabels(
        {tr("Name"), tr("Type"), tr("TTL (seconds)"), tr("Value")});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSortingEnabled(true);
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    root->addWidget(table_, 1);

    auto* copyShortcut = new QShortcut(QKeySequence::Copy, table_);
    copyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copyShortcut, &QShortcut::activated, this, &DnsCheckerPage::copySelectedValues);
    connect(table_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (!table_->indexAt(pos).isValid()) return;
        QMenu menu(this);
        QAction* copy = menu.addAction(tr("Copy Value"));
        if (menu.exec(table_->viewport()->mapToGlobal(pos)) == copy) {
            copySelectedValues();
        }
    });

    connect(checkButton_, &QPushButton::clicked, this, &DnsCheckerPage::check);
    connect(input_, &QLineEdit::returnPressed, this, &DnsCheckerPage::check);
    connect(exportButton_, &QPushButton::clicked, this, &DnsCheckerPage::exportCsv);

    connect(checker_, &DnsChecker::started, this,
            [this](const QString& host, const QString& resolver, int total) {
                checking_ = true;
                hostLabel_->setText(tr("Host: %1").arg(host));
                resolverLabel_->setText(tr("Resolver: %1").arg(resolver));
                progressLabel_->setText(tr("Completed %1 of %2").arg(0).arg(total));
                setMessage(QString(), false);
                updateExportState();
            });
    connect(checker_, &DnsChecker::progress, this, [this](int completed, int total) {
        progressLabel_->setText(tr("Completed %1 of %2").arg(completed).arg(total));
    });
    connect(checker_, &DnsChecker::rejected, this, [this](const QString& message) {
        checking_ = false;
        setMessage(message, true);
        updateExportState();
    });
    connect(checker_, &DnsChecker::finished, this, [this](const dnschecker::Result& result) {
        checking_ = false;
        showResult(result);
        emit lookupFinished(result);
    });
}

DnsCheckerPage::~DnsCheckerPage() = default;

void DnsCheckerPage::setEndpoint(const DnsChecker::Endpoint& endpoint) {
    checker_->setEndpoint(endpoint);
}

void DnsCheckerPage::setEndpointProvider(DnsChecker::EndpointProvider provider) {
    checker_->setEndpointProvider(std::move(provider));
}

void DnsCheckerPage::setExportPathProvider(std::function<QString()> provider) {
    exportPathProvider_ = std::move(provider);
}

void DnsCheckerPage::setMessage(const QString& text, bool error) {
    if (!messageLabel_) return;
    messageLabel_->setText(text);
    messageLabel_->setStyleSheet(
        QStringLiteral("color: %1;").arg((error ? Theme::danger() : Theme::textMuted()).name()));
    messageLabel_->setVisible(!text.isEmpty());
}

void DnsCheckerPage::clearResults() {
    table_->setRowCount(0);
    hostLabel_->clear();
    resolverLabel_->clear();
    progressLabel_->clear();
    setMessage(QString(), false);
    updateExportState();
}

void DnsCheckerPage::check() {
    clearResults();
    checking_ = true;
    updateExportState();
    const bool accepted = checker_->check(input_->text());
    if (!accepted) {
        checking_ = false;
        updateExportState();
    }
}

void DnsCheckerPage::updateExportState() {
    if (!exportButton_) return;
    exportButton_->setEnabled(!checking_ && !displayedRows().isEmpty());
}

void DnsCheckerPage::showResult(const dnschecker::Result& result) {
    hostLabel_->setText(tr("Host: %1").arg(result.host));
    resolverLabel_->setText(tr("Resolver: %1").arg(result.resolver));
    progressLabel_->setText(
        tr("Completed %1 of %2").arg(result.statuses.size()).arg(result.statuses.size()));

    QVector<QPair<QString, QPair<QString, QString>>> statusRows;
    for (const dnschecker::QuestionStatus& status : result.statuses) {
        if (status.state == dnschecker::QuestionStatus::State::Ok && !status.answers.isEmpty()) {
            continue;
        }
        statusRows.push_back({status.question.owner,
                               {QString::fromStdString(dns::typeName(status.question.type)),
                                status.state == dnschecker::QuestionStatus::State::Ok
                                    ? tr("No records")
                                    : status.detail}});
    }
    if (!result.ptrSkipReason.isEmpty()) {
        statusRows.push_back({result.host, {QStringLiteral("PTR"), result.ptrSkipReason}});
    }

    table_->setSortingEnabled(false);
    table_->setRowCount(result.rows.size() + statusRows.size());
    for (int row = 0; row < result.rows.size(); ++row) {
        const dnschecker::Answer& answer = result.rows[row];
        table_->setItem(row, 0, new QTableWidgetItem(answer.name));
        table_->setItem(row, 1, new QTableWidgetItem(answer.type));
        table_->setItem(row, 2, new NumericTableItem(QString::number(answer.ttl), answer.ttl));
        table_->setItem(row, 3, new QTableWidgetItem(answer.value));
    }
    for (int index = 0; index < statusRows.size(); ++index) {
        const int row = result.rows.size() + index;
        auto* nameItem = new QTableWidgetItem(statusRows[index].first);
        nameItem->setData(kStatusRowRole, true);
        table_->setItem(row, 0, nameItem);
        table_->setItem(row, 1, new QTableWidgetItem(statusRows[index].second.first));
        table_->setItem(row, 2, new NumericTableItem(QString(), std::numeric_limits<qulonglong>::max()));
        table_->setItem(row, 3, new QTableWidgetItem(statusRows[index].second.second));
    }
    table_->setSortingEnabled(true);
    table_->sortItems(2, Qt::AscendingOrder);

    updateExportState();
}

QVector<dnschecker::Answer> DnsCheckerPage::displayedRows() const {
    QVector<dnschecker::Answer> rows;
    rows.reserve(table_->rowCount());
    for (int row = 0; row < table_->rowCount(); ++row) {
        const QTableWidgetItem* name = table_->item(row, 0);
        const QTableWidgetItem* type = table_->item(row, 1);
        const QTableWidgetItem* ttl = table_->item(row, 2);
        const QTableWidgetItem* value = table_->item(row, 3);
        if (!name || !type || !ttl || !value) continue;
        if (name->data(kStatusRowRole).toBool()) continue;
        dnschecker::Answer answer;
        answer.name = name->text();
        answer.type = type->text();
        answer.ttl = ttl->text().toUInt();
        answer.value = value->text();
        rows.push_back(answer);
    }
    return rows;
}

void DnsCheckerPage::copySelectedValues() {
    QStringList values;
    const QModelIndexList rows = table_->selectionModel()
                                      ? table_->selectionModel()->selectedRows(3)
                                      : QModelIndexList();
    for (const QModelIndex& index : rows) {
        values << index.data(Qt::DisplayRole).toString();
    }
    if (values.isEmpty() && table_->currentRow() >= 0) {
        if (const QTableWidgetItem* item = table_->item(table_->currentRow(), 3)) {
            values << item->text();
        }
    }
    if (!values.isEmpty()) {
        QApplication::clipboard()->setText(values.join(QLatin1Char('\n')));
    }
}

void DnsCheckerPage::exportCsv() {
    if (checking_ || table_->rowCount() == 0) return;
    const QString path = exportPathProvider_
                              ? exportPathProvider_()
                              : QFileDialog::getSaveFileName(this, tr("Export CSV"),
                                                              QStringLiteral("dns-check.csv"),
                                                              tr("CSV Files (*.csv)"));
    if (path.isEmpty()) return;

    const QByteArray data = dnschecker::serializeCsv(displayedRows());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setMessage(tr("Could not write %1: %2").arg(path, file.errorString()), true);
        return;
    }
    if (file.write(data) != data.size()) {
        const QString error = file.errorString();
        file.cancelWriting();
        setMessage(tr("Could not write %1: %2").arg(path, error), true);
        return;
    }
    if (!file.commit()) {
        setMessage(tr("Could not write %1: %2").arg(path, file.errorString()), true);
        return;
    }
    setMessage(tr("Saved %1").arg(path), false);
}
