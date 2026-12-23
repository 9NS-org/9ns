#include "ui/dialogs/PoolDialog.h"
#include "ui/widgets/FormFields.h"
#include "ui/widgets/HelpButton.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QAbstractItemView>
#include <QBrush>
#include <QEvent>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int kPoolMemberRole = Qt::UserRole + 1;
}

PoolDialog::PoolDialog(PoolConfig& pool, const std::vector<UpstreamConfig>& availableUpstreams, QWidget* parent)
    : QDialog(parent), pool_(pool), upstreams_(availableUpstreams) {
    setWindowTitle(pool_.name.empty() ? tr("Add DNS Server Pool") : tr("Edit DNS Server Pool"));
    resize(560, 500);
    buildUi();
}

void PoolDialog::buildUi() {
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setText(QString::fromStdString(pool_.name));

    strategyCombo_ = new QComboBox(this);
    strategyCombo_->addItem(tr("Failover (Priority order)"), QStringLiteral("failover"));
    strategyCombo_->addItem(tr("Round Robin (Balanced load)"), QStringLiteral("round_robin"));
    strategyCombo_->addItem(tr("Fastest (Lowest latency)"), QStringLiteral("fastest"));
    strategyCombo_->addItem(tr("Random"), QStringLiteral("random"));

    FormFields::selectData(strategyCombo_, QString::fromStdString(pool_.strategy));

    form->addRow(tr("Pool Name:"), nameEdit_);
    form->addRow(tr("Strategy:"), FormFields::withHelp(strategyCombo_, new HelpButton(
        QCoreApplication::translate("ServersPoolsPage",
            "Pools group DNS servers and pick one per query using a balancing strategy. "
            "Use a pool as the default target or from a rule."), this)));
    root->addLayout(form);

    auto* memberHeadingRow = new QHBoxLayout();
    auto* memberHeading = new QLabel(tr("Pool member servers"), this);
    QFont headingFont = memberHeading->font();
    headingFont.setBold(true);
    memberHeading->setFont(headingFont);
    memberHeadingRow->addWidget(memberHeading);
    auto* memberHelp = new HelpButton(
        tr("Select the servers to include . For failover, order below sets priority (top --> first)."), this);
    memberHelp->setObjectName(QStringLiteral("poolMemberHelp"));
    memberHeadingRow->addWidget(memberHelp);
    memberHeadingRow->addStretch(1);
    root->addLayout(memberHeadingRow);

    auto* searchRow = new QHBoxLayout();
    auto* searchLabel = new QLabel(tr("Find server:"), this);
    serverSearch_ = new QLineEdit(this);
    serverSearch_->setObjectName(QStringLiteral("poolServerSearch"));
    serverSearch_->setPlaceholderText(tr("Filter by server name or protocol…"));
    serverSearch_->setClearButtonEnabled(true);
    serverSearch_->setAccessibleName(tr("Filter pool member servers"));
    searchLabel->setBuddy(serverSearch_);
    connect(serverSearch_, &QLineEdit::textChanged, this, &PoolDialog::filterServers);
    searchRow->addWidget(searchLabel);
    searchRow->addWidget(serverSearch_, 1);
    root->addLayout(searchRow);

    auto* selectionRow = new QHBoxLayout();
    auto* selectAllButton = new QPushButton(tr("Select all"), this);
    selectAllButton->setObjectName(QStringLiteral("poolSelectAllServers"));
    selectAllButton->setToolTip(tr("Include every server in this pool"));
    connect(selectAllButton, &QPushButton::clicked, this, &PoolDialog::selectAllServers);
    auto* clearSelectionButton = new QPushButton(tr("Clear selection"), this);
    clearSelectionButton->setObjectName(QStringLiteral("poolClearServerSelection"));
    clearSelectionButton->setToolTip(tr("Remove every server from this pool"));
    connect(clearSelectionButton, &QPushButton::clicked, this, &PoolDialog::clearServerSelection);
    selectionSummary_ = new QLabel(this);
    selectionSummary_->setObjectName(QStringLiteral("poolSelectionSummary"));
    selectionRow->addWidget(selectAllButton);
    selectionRow->addWidget(clearSelectionButton);
    selectionRow->addStretch(1);
    selectionRow->addWidget(selectionSummary_);
    root->addLayout(selectionRow);

    auto* listRow = new QHBoxLayout();
    serverList_ = new QListWidget(this);
    serverList_->setObjectName(QStringLiteral("poolServerList"));
    serverList_->setAccessibleName(tr("Pool member servers"));
    serverList_->setAccessibleDescription(
        tr("Select a server to include it. Use Move Up/Down to change priority."));
    serverList_->setAlternatingRowColors(true);
    serverList_->setUniformItemSizes(true);
    serverList_->setSelectionMode(QAbstractItemView::SingleSelection);
    std::vector<std::string> upstreamNames;
    upstreamNames.reserve(upstreams_.size());
    for (const auto& u : upstreams_) {
        upstreamNames.push_back(u.name);
    }
    for (const auto& name : poolMemberListOrder(pool_.servers, upstreamNames)) {
        const auto up = std::find_if(upstreams_.begin(), upstreams_.end(),
                                     [&](const UpstreamConfig& u) { return u.name == name; });
        auto* item = new QListWidgetItem(serverList_);
        item->setData(Qt::UserRole, QString::fromStdString(name));
        if (up != upstreams_.end()) {
            item->setText(QString::fromStdString(name) + " (" + QString::fromStdString(up->type) + ")");
        } else {
            item->setText(QString::fromStdString(name) + tr(" (missing)"));
        }
        item->setToolTip(up != upstreams_.end()
                             ? tr("%1 — %2").arg(QString::fromStdString(name), QString::fromStdString(up->type))
                             : tr("This pool member no longer exists in the server list."));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setData(kPoolMemberRole,
                      std::find(pool_.servers.begin(), pool_.servers.end(), name) != pool_.servers.end());
        refreshPoolItemDisplay(item);
    }
    listRow->addWidget(serverList_, 1);

    auto* moveCol = new QVBoxLayout();
    moveUpBtn_ = new QPushButton(tr("Move Up"), this);
    moveUpBtn_->setObjectName(QStringLiteral("poolMoveUp"));
    moveUpBtn_->setToolTip(tr("Raise the selected member's priority"));
    moveUpBtn_->setAccessibleName(tr("Move selected pool member up"));
    connect(moveUpBtn_, &QPushButton::clicked, this, &PoolDialog::onMoveUp);
    moveCol->addWidget(moveUpBtn_);
    moveDownBtn_ = new QPushButton(tr("Move Down"), this);
    moveDownBtn_->setObjectName(QStringLiteral("poolMoveDown"));
    moveDownBtn_->setToolTip(tr("Lower the selected member's priority"));
    moveDownBtn_->setAccessibleName(tr("Move selected pool member down"));
    connect(moveDownBtn_, &QPushButton::clicked, this, &PoolDialog::onMoveDown);
    moveCol->addWidget(moveDownBtn_);
    moveCol->addStretch(1);
    listRow->addLayout(moveCol);
    root->addLayout(listRow);
    connect(serverList_, &QListWidget::itemClicked, this, &PoolDialog::togglePoolMember);
    serverList_->viewport()->installEventFilter(this);
    serverList_->installEventFilter(this);

    root->addWidget(FormFields::saveCancelButtons(this, &PoolDialog::onSaveClicked));
    connect(serverList_, &QListWidget::currentRowChanged, this, [this] {
        updateMoveButtonState();
    });
    updateMoveButtonState();
    updateSelectionSummary();
}

bool PoolDialog::isPoolItemSelected(QListWidgetItem* item) const {
    return item != nullptr && item->data(kPoolMemberRole).toBool();
}

void PoolDialog::setPoolItemSelected(QListWidgetItem* item, bool selected) {
    if (item == nullptr) {
        return;
    }
    item->setData(kPoolMemberRole, selected);
    refreshPoolItemDisplay(item);
    updateSelectionSummary();
}

void PoolDialog::refreshPoolItemDisplay(QListWidgetItem* item) {
    const QString name = item->data(Qt::UserRole).toString();
    const auto up = std::find_if(upstreams_.begin(), upstreams_.end(),
                                 [&](const UpstreamConfig& u) { return u.name == name.toStdString(); });
    item->setText(up != upstreams_.end()
                      ? name + " (" + QString::fromStdString(up->type) + ")"
                      : name + tr(" (missing)"));
    item->setIcon(isPoolItemSelected(item)
                      ? QIcon(QStringLiteral(":/icons/resolver-checked.svg"))
                      : QIcon());
    item->setForeground(QBrush());  // Qt::NoBrush: default text color
}

void PoolDialog::togglePoolMember(QListWidgetItem* item) {
    if (item != nullptr) {
        setPoolItemSelected(item, !isPoolItemSelected(item));
    }
}

bool PoolDialog::eventFilter(QObject* watched, QEvent* event) {
    if ((watched == serverList_ || watched == serverList_->viewport()) && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Space && serverList_->currentItem() != nullptr) {
            togglePoolMember(serverList_->currentItem());
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void PoolDialog::filterServers(const QString& query) {
    const QString needle = query.trimmed();
    for (int row = 0; row < serverList_->count(); ++row) {
        auto* item = serverList_->item(row);
        item->setHidden(!item->text().contains(needle, Qt::CaseInsensitive));
    }
}

void PoolDialog::selectAllServers() {
    for (int row = 0; row < serverList_->count(); ++row) {
        setPoolItemSelected(serverList_->item(row), true);
    }
}

void PoolDialog::clearServerSelection() {
    for (int row = 0; row < serverList_->count(); ++row) {
        setPoolItemSelected(serverList_->item(row), false);
    }
}

void PoolDialog::updateSelectionSummary() {
    int selected = 0;
    for (int row = 0; row < serverList_->count(); ++row) {
        if (isPoolItemSelected(serverList_->item(row))) ++selected;
    }
    selectionSummary_->setText(tr("%1 of %2 servers selected").arg(selected).arg(serverList_->count()));
}

void PoolDialog::onMoveUp() {
    const int row = serverList_->currentRow();
    if (row <= 0) {
        return;
    }
    auto* item = serverList_->takeItem(row);
    serverList_->insertItem(row - 1, item);
    serverList_->setCurrentItem(item);
    updateMoveButtonState();
}

void PoolDialog::onMoveDown() {
    const int row = serverList_->currentRow();
    if (row < 0 || row >= serverList_->count() - 1) {
        return;
    }
    auto* item = serverList_->takeItem(row);
    serverList_->insertItem(row + 1, item);
    serverList_->setCurrentItem(item);
    updateMoveButtonState();
}

void PoolDialog::updateMoveButtonState() {
    const int row = serverList_->currentRow();
    moveUpBtn_->setEnabled(row > 0);
    moveDownBtn_->setEnabled(row >= 0 && row + 1 < serverList_->count());
}

void PoolDialog::onSaveClicked() {
    const QString name = nameEdit_->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid Name"), tr("Please provide a name for this pool."));
        return;
    }
    std::vector<std::string> chosen;
    for (int i = 0; i < serverList_->count(); ++i) {
        auto* item = serverList_->item(i);
        if (isPoolItemSelected(item)) {
            chosen.push_back(item->data(Qt::UserRole).toString().toStdString());
        }
    }
    if (chosen.empty()) {
        QMessageBox::warning(this, tr("Empty Pool"), tr("Please select at least one server to include in this pool."));
        return;
    }

    pool_.name = name.toStdString();
    pool_.strategy = strategyCombo_->currentData().toString().toStdString();
    pool_.servers = std::move(chosen);
    accept();
}
