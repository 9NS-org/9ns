#include "ui/pages/RulesPage.h"

#include <QAction>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/dialogs/RuleDialog.h"
#include "ui/widgets/HelpButton.h"
#include "ui/theme/Theme.h"

namespace {

QString actionLabel(const std::string& action) {
    if (action == "process" || action == "forward")
        return QCoreApplication::translate("RuleDialog", "Process (Forward to Server/Pool)");
    if (action == "block") return QCoreApplication::translate("RuleDialog", "Block Query");
    if (action == "bypass") return QCoreApplication::translate("RuleDialog", "Bypass Proxy (Direct to System DNS)");
    if (action == "local") return QCoreApplication::translate("RuleDialog", "Local Static IP");
    return QString::fromStdString(action);
}

QString blockModeLabel(const std::string& mode) {
    if (mode == "nxdomain") return QCoreApplication::translate("RuleDialog", "NXDOMAIN (Domain not found)");
    if (mode == "null_ip") return QCoreApplication::translate("RuleDialog", "Null IP (0.0.0.0 / ::)");
    if (mode == "refused") return QCoreApplication::translate("RuleDialog", "REFUSED (Refused error)");
    if (mode == "drop") return QCoreApplication::translate("RuleDialog", "DROP (Silent drop, no response)");
    return QString::fromStdString(mode);
}

}  // namespace

RulesPage::RulesPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal());
    root->setSpacing(Theme::spacingNormal());

    auto* helpRow = new QHBoxLayout();
    auto* help = new HelpButton(
        tr("Rules are evaluated top to bottom; the first match wins. Use Move Up / Move Down "
           "(or Alt+Up / Alt+Down) to change the order."), this);
    help->setObjectName(QStringLiteral("rulesHelp"));
    helpRow->addWidget(help);
    helpRow->addStretch(1);
    root->addLayout(helpRow);

    ruleTable_ = new QTableWidget(0, 4, this);
    ruleTable_->setHorizontalHeaderLabels({tr("Name"), tr("Hostnames"), tr("Action"), tr("Details")});
    ruleTable_->horizontalHeader()->setStretchLastSection(true);
    ruleTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ruleTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    ruleTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    ruleTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    ruleTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    ruleTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ruleTable_->setAccessibleName(tr("Rule list (first match wins)"));
    connect(ruleTable_, &QTableWidget::itemSelectionChanged, this, &RulesPage::updateActionState);
    connect(ruleTable_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        emit editRequested(row);
    });
    ruleTable_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ruleTable_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex index = ruleTable_->indexAt(pos);
        if (!index.isValid()) return;
        const int row = index.row();
        if (row < 0 || row >= ruleTable_->rowCount()) return;
        ruleTable_->selectRow(row);
        const auto movable = [this](int i) {
            auto* item = ruleTable_->item(i, 0);
            return item && !item->data(Qt::UserRole).toBool();
        };
        const bool ordinary = movable(row);
        QMenu menu(this);
        menu.setObjectName(QStringLiteral("ruleContextMenu"));
        QAction* editAction = menu.addAction(tr("Edit…"));
        QAction* moveUpAction = menu.addAction(tr("Move Up"));
        QAction* moveDownAction = menu.addAction(tr("Move Down"));
        menu.addSeparator();
        QAction* deleteAction = menu.addAction(tr("Delete"));
        moveUpAction->setEnabled(ordinary && row > 0 && movable(row - 1));
        moveDownAction->setEnabled(ordinary && row + 1 < ruleTable_->rowCount()
                                    && movable(row + 1));
        deleteAction->setEnabled(ordinary);
        QAction* chosen = menu.exec(ruleTable_->viewport()->mapToGlobal(pos));
        if (chosen == editAction) {
            emit editRequested(row);
        } else if (chosen == moveUpAction) {
            emit moveRequested(row, -1);
        } else if (chosen == moveDownAction) {
            emit moveRequested(row, 1);
        } else if (chosen == deleteAction) {
            emit deleteRequested(row);
        }
    });
    root->addWidget(ruleTable_, 1);

    auto* actions = new QHBoxLayout();
    auto* addButton = new QPushButton(tr("Add Rule…"), this);
    connect(addButton, &QPushButton::clicked, this, &RulesPage::addRequested);
    editButton_ = new QPushButton(tr("Edit…"), this);
    connect(editButton_, &QPushButton::clicked, this, [this] {
        emit editRequested(selectedRow());
    });
    deleteButton_ = new QPushButton(tr("Delete"), this);
    connect(deleteButton_, &QPushButton::clicked, this, [this] {
        emit deleteRequested(selectedRow());
    });
    upButton_ = new QPushButton(tr("Move Up"), this);
    upButton_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Up));
    connect(upButton_, &QPushButton::clicked, this, [this] {
        emit moveRequested(selectedRow(), -1);
    });
    downButton_ = new QPushButton(tr("Move Down"), this);
    downButton_->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Down));
    connect(downButton_, &QPushButton::clicked, this, [this] {
        emit moveRequested(selectedRow(), 1);
    });
    actions->addWidget(addButton);
    actions->addWidget(editButton_);
    actions->addWidget(deleteButton_);
    actions->addSpacing(Theme::spacingLarge());
    actions->addWidget(upButton_);
    actions->addWidget(downButton_);
    actions->addStretch(1);
    root->addLayout(actions);

    updateActionState();
}

void RulesPage::setRules(const std::vector<RuleConfig>& rules) {
    const int selected = selectedRow();
    ruleTable_->setRowCount(static_cast<int>(rules.size()));
    for (int i = 0; i < static_cast<int>(rules.size()); ++i) {
        const RuleConfig& r = rules[static_cast<size_t>(i)];
        auto* name = new QTableWidgetItem(QString::fromStdString(r.name));
        name->setData(Qt::UserRole, r.isDefaultRule);
        ruleTable_->setItem(i, 0, name);
        QStringList hosts;
        for (const auto& h : r.hostnames) hosts << QString::fromStdString(h);
        if (hosts.isEmpty() && !r.pattern.empty()) hosts << QString::fromStdString(r.pattern);
        if (!r.hostsFile.empty()) hosts << tr("[Hosts File]");
        auto* hostsItem = new QTableWidgetItem(hosts.join(QStringLiteral(", ")));
        hostsItem->setToolTip(hosts.join(QLatin1Char('\n')));
        ruleTable_->setItem(i, 1, hostsItem);
        ruleTable_->setItem(i, 2, new QTableWidgetItem(actionLabel(r.action)));
        QString details = QString::fromStdString(!r.target.empty() ? r.target : r.upstream);
        if (r.isDefaultRule && details.isEmpty() && (r.action == "process" || r.action == "forward"))
            details = tr("Default");
        if (r.action == "block") details = blockModeLabel(r.blockMode);
        if (r.action == "local") details = QString::fromStdString(r.localIp);
        ruleTable_->setItem(i, 3, new QTableWidgetItem(details));
    }
    if (selected >= 0 && selected < ruleTable_->rowCount()) {
        ruleTable_->selectRow(selected);
    }
    updateActionState();
}

int RulesPage::selectedRow() const {
    return ruleTable_->currentRow();
}

bool RulesPage::runRuleDialog(RuleConfig& rule, const std::vector<UpstreamConfig>& upstreams,
                              const std::vector<PoolConfig>& pools,
                              const std::vector<InterfaceInfo>& interfaces) {
    RuleDialog dlg(rule, upstreams, pools, interfaces, this);
    return dlg.exec() == QDialog::Accepted;
}

void RulesPage::selectRow(int row) {
    if (row >= 0 && row < ruleTable_->rowCount()) {
        ruleTable_->selectRow(row);
    }
}

void RulesPage::updateActionState() {
    const int row = selectedRow();
    const auto movable = [this](int i) {
        auto* item = ruleTable_->item(i, 0);
        return item && !item->data(Qt::UserRole).toBool();
    };
    const bool selected = row >= 0 && row < ruleTable_->rowCount();
    const bool ordinary = selected && movable(row);
    editButton_->setEnabled(selected);
    deleteButton_->setEnabled(ordinary);
    upButton_->setEnabled(ordinary && row > 0 && movable(row - 1));
    downButton_->setEnabled(ordinary && row + 1 < ruleTable_->rowCount() && movable(row + 1));
}
