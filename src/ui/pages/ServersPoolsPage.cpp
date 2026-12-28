#ifdef NS9_PERSONAL_DNS
#include "ui/personal/PersonalPage.h"
#endif
#include "ui/pages/ServersPoolsPage.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QModelIndex>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <vector>

#include "ui/widgets/HelpButton.h"
#include "ui/widgets/SelectableTable.h"
#include "ui/theme/Theme.h"
#include "ui/dialogs/PoolDialog.h"
#include "ui/dialogs/PublicResolversDialog.h"
#include "ui/dialogs/ServerDialog.h"
#include "ui/pages/DnsCheckerPage.h"
#include "ui/pages/RulesPage.h"

#include <QMessageBox>

namespace {

QString ednsSummary(const EdnsConfig& edns) {
    if (!edns.enabled) return QString::fromUtf8("\u2014");
    QStringList parts{QString::number(edns.payloadSize)};
    if (edns.clientSubnet) parts << QStringLiteral("ECS/%1").arg(edns.clientSubnetPrefixV4);
    if (edns.nsid) parts << QStringLiteral("NSID");
    if (edns.cookies) parts << QStringLiteral("COOKIES");
    if (!edns.options.empty()) parts << QStringLiteral("+%1").arg(edns.options.size());
    return parts.join(QStringLiteral(" \u00b7 "));
}

QString strategyLabel(const PoolConfig& pool) {
    if (pool.strategy == "failover")
        return QCoreApplication::translate("PoolDialog", "Failover (Priority order)");
    if (pool.strategy == "round_robin")
        return QCoreApplication::translate("PoolDialog", "Round Robin (Balanced load)");
    if (pool.strategy == "fastest")
        return QCoreApplication::translate("PoolDialog", "Fastest (Lowest latency)");
    if (pool.strategy == "random") return QCoreApplication::translate("PoolDialog", "Random");
    return QString::fromStdString(pool.strategy);
}

HelpButton* helpButton(const QString& text, QWidget* parent, const QString& objectName) {
    auto* button = new HelpButton(text, parent);
    button->setObjectName(objectName);
    return button;
}

QPushButton* actionButton(QWidget* parent, const QString& text, const QString& objectName,
                          bool primary = false) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    if (primary) {
        button->setDefault(true);
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background: #0f766e; border-color: #0f766e; color: white; font-weight: 600; padding: 6px 12px; }"
            "QPushButton:hover { background: #115e59; }"
            "QPushButton:pressed { background: #134e4a; }"
            "QPushButton:disabled { background: #94a3b8; border-color: #94a3b8; color: #e2e8f0; }"));
    }
    return button;
}

QHBoxLayout* actionRow(const std::vector<QPushButton*>& primary,
                       const std::vector<QPushButton*>& secondary,
                       const std::vector<QPushButton*>& tertiary, QLabel* selection) {
    auto* row = new QHBoxLayout();
    row->setSpacing(Theme::spacingSmall());
    for (size_t i = 0; i < primary.size(); ++i) {
        if (i) row->addSpacing(4);
        row->addWidget(primary[i]);
    }
    if (!secondary.empty()) {
        row->addSpacing(Theme::spacingLarge());
        for (auto* button : secondary) row->addWidget(button);
    }
    if (!tertiary.empty()) {
        row->addSpacing(Theme::spacingLarge());
        for (auto* button : tertiary) row->addWidget(button);
    }
    row->addStretch(1);
    selection->setStyleSheet(QStringLiteral("color: #64748B;"));
    row->addWidget(selection);
    return row;
}

}  // namespace

ServersPoolsPage::ServersPoolsPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("serversPoolsTabs"));
    tabs_->setDocumentMode(true);
    tabs_->setUsesScrollButtons(true);
    root->addWidget(tabs_, 1);
    auto* serversPage = new QWidget(tabs_);
    auto* serversLayout = new QVBoxLayout(serversPage);
    serversLayout->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(),
                                       Theme::spacingNormal(), Theme::spacingNormal());
    serversLayout->setSpacing(Theme::spacingNormal());

    auto* routing = new QGroupBox(tr("Default Target"), serversPage);
    routing->setObjectName(QStringLiteral("routingCard"));
    auto* routingLayout = new QVBoxLayout(routing);
    routingLayout->setSpacing(Theme::spacingSmall());
    auto* targetRow = new QHBoxLayout();
    auto* targetLabel = new QLabel(tr("Default &target:"), routing);
    defaultTargetCombo_ = new QComboBox(routing);
    defaultTargetCombo_->setObjectName(QStringLiteral("defaultTarget"));
    defaultTargetCombo_->setAccessibleName(tr("Default upstream or pool"));
    defaultTargetCombo_->setMinimumWidth(240);
    targetLabel->setBuddy(defaultTargetCombo_);
    connect(defaultTargetCombo_, &QComboBox::currentIndexChanged, this, [this] {
        emit defaultTargetChanged(defaultTargetCombo_->currentData().toString());
    });
    targetRow->addWidget(targetLabel);
    targetRow->addWidget(defaultTargetCombo_, 1);
    targetRow->addStretch(2);
    targetRow->addWidget(helpButton(
        tr("Queries without a matching rule use this upstream or pool. Rules always win first."),
        routing, QStringLiteral("defaultTargetHelp")));
    routingLayout->addLayout(targetRow);
    serversLayout->addWidget(routing);

    auto* upstreamBox = new QGroupBox(tr("DNS Servers"), serversPage);
    upstreamBox->setObjectName(QStringLiteral("dnsServersGroup"));
    auto* upstreamLayout = new QVBoxLayout(upstreamBox);
    upstreamLayout->setSpacing(Theme::spacingNormal());

    auto* upstreamHeader = new QHBoxLayout();
    upstreamHeader->addWidget(helpButton(
        tr("Encrypted or plain resolvers that answer queries"), upstreamBox,
        QStringLiteral("dnsServersHelp")));
    upstreamHeader->addStretch(1);
#ifdef NS9_PERSONAL_DNS
    auto* setup = actionButton(upstreamBox, tr("Set up personal server…"),
                               QStringLiteral("setupPersonalServerButton"));
    upstreamHeader->addWidget(setup);
#endif
    auto* resolversButton = actionButton(upstreamBox, tr("Public Resolvers\u2026"),
                                         QStringLiteral("openPublicResolversButton"));
    connect(resolversButton, &QPushButton::clicked, this, &ServersPoolsPage::openPublicResolversRequested);
    upstreamHeader->addWidget(resolversButton);
    upstreamLayout->addLayout(upstreamHeader);

    upstreamTable_ = new SelectableTable(QStringLiteral("serversPools/upstream"),
                                         tr("Upstream servers"), upstreamBox);
    upstreamTable_->setColumns({{tr("Name")}, {tr("Protocol")}, {tr("Address")},
                                {tr("Port"), /*numeric=*/true}, {tr("EDNS")}, {tr("Status")}});
    connect(upstreamTable_, &SelectableTable::selectionChanged, this, &ServersPoolsPage::updateActionState);
    connect(upstreamTable_, &SelectableTable::rowActivated, this, [this](const QString& id) {
        upstreamTable_->setSelectedIds({id});
        emit editUpstreamRequested(id);
    });
    upstreamTable_->tableWidget()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(upstreamTable_->tableWidget(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
                QTableWidget* view = upstreamTable_->tableWidget();
                const QModelIndex index = view->indexAt(pos);
                if (!index.isValid()) return;
                const QString id = index.data(Qt::UserRole).toString();
                if (id.isEmpty()) return;
                upstreamTable_->setSelectedIds({id});
                QMenu menu(this);
                menu.setObjectName(QStringLiteral("upstreamContextMenu"));
                QAction* editAction = menu.addAction(tr("Edit…"));
                QAction* testAction = menu.addAction(tr("Test"));
                menu.addSeparator();
                QAction* deleteAction = menu.addAction(tr("Delete"));
                QAction* chosen = menu.exec(view->viewport()->mapToGlobal(pos));
                if (chosen == editAction) {
                    emit editUpstreamRequested(id);
                } else if (chosen == testAction) {
                    emit testUpstreamsRequested(QStringList{id});
                } else if (chosen == deleteAction) {
                    emit deleteUpstreamsRequested(QStringList{id});
                }
            });
    upstreamLayout->addWidget(upstreamTable_, 1);

    auto* addUpstreamButton = actionButton(upstreamBox, tr("Add DNS Server\u2026"),
                                          QStringLiteral("addUpstreamButton"), /*primary=*/true);
    connect(addUpstreamButton, &QPushButton::clicked, this, &ServersPoolsPage::addUpstreamRequested);
    editUpstreamButton_ = actionButton(upstreamBox, tr("Edit\u2026"), QStringLiteral("editUpstreamButton"));
    connect(editUpstreamButton_, &QPushButton::clicked, this, [this] {
        const QStringList ids = upstreamTable_->selectedIds();
        if (ids.size() == 1) emit editUpstreamRequested(ids.front());
    });
    deleteUpstreamButton_ = actionButton(upstreamBox, tr("Delete"), QStringLiteral("deleteUpstreamButton"));
    connect(deleteUpstreamButton_, &QPushButton::clicked, this, [this] {
        const QStringList ids = upstreamTable_->selectedIds();
        if (!ids.isEmpty()) emit deleteUpstreamsRequested(ids);
    });
    testUpstreamButton_ = actionButton(upstreamBox, tr("Test"), QStringLiteral("testUpstreamButton"));
    connect(testUpstreamButton_, &QPushButton::clicked, this, [this] {
        const QStringList ids = upstreamTable_->selectedIds();
        if (!ids.isEmpty()) emit testUpstreamsRequested(ids);
    });
    clearUpstreamButton_ = actionButton(upstreamBox, tr("Clear selection"),
                                        QStringLiteral("clearUpstreamSelectionButton"));
    connect(clearUpstreamButton_, &QPushButton::clicked, upstreamTable_, &SelectableTable::clearSelection);
    upstreamSelectionLabel_ = new QLabel(this);
    upstreamSelectionLabel_->setObjectName(QStringLiteral("upstreamSelectionCount"));
    upstreamLayout->addLayout(actionRow({addUpstreamButton, editUpstreamButton_, deleteUpstreamButton_},
                                        {testUpstreamButton_}, {clearUpstreamButton_},
                                        upstreamSelectionLabel_));
    upstreamActionMessage_ = new QLabel(upstreamBox);
    upstreamActionMessage_->setObjectName(QStringLiteral("upstreamActionMessage"));
    upstreamActionMessage_->setTextFormat(Qt::PlainText);
    upstreamActionMessage_->setWordWrap(true);
    upstreamActionMessage_->setVisible(false);
    upstreamLayout->addWidget(upstreamActionMessage_);
    serversLayout->addWidget(upstreamBox, 1);
    auto* poolsPage = new QWidget(tabs_);
    auto* poolsLayout = new QVBoxLayout(poolsPage);
    poolsLayout->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(),
                                    Theme::spacingNormal(), Theme::spacingNormal());
    poolsLayout->setSpacing(Theme::spacingNormal());

    auto* poolBox = new QGroupBox(tr("Pools"), poolsPage);
    poolBox->setObjectName(QStringLiteral("poolsGroup"));
    auto* poolLayout = new QVBoxLayout(poolBox);
    poolLayout->setSpacing(Theme::spacingNormal());

    auto* poolHeader = new QHBoxLayout();
    poolHeader->addStretch(1);
    poolHeader->addWidget(helpButton(
        tr("Pools group DNS servers and pick one per query using a balancing strategy. "
           "Use a pool as the default target or from a rule."), poolBox,
        QStringLiteral("poolsHelp")));
    poolLayout->addLayout(poolHeader);

    poolTable_ = new SelectableTable(QStringLiteral("serversPools/pool"), tr("Server pools"), poolBox);
    poolTable_->setColumns({{tr("Name")}, {tr("Strategy")}, {tr("Members")}});
    connect(poolTable_, &SelectableTable::selectionChanged, this, &ServersPoolsPage::updateActionState);
    connect(poolTable_, &SelectableTable::rowActivated, this, [this](const QString& id) {
        poolTable_->setSelectedIds({id});
        emit editPoolRequested(id);
    });
    poolTable_->tableWidget()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(poolTable_->tableWidget(), &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
                QTableWidget* view = poolTable_->tableWidget();
                const QModelIndex index = view->indexAt(pos);
                if (!index.isValid()) return;
                const QString id = index.data(Qt::UserRole).toString();
                if (id.isEmpty()) return;
                poolTable_->setSelectedIds({id});
                QMenu menu(this);
                menu.setObjectName(QStringLiteral("poolContextMenu"));
                QAction* editAction = menu.addAction(tr("Edit…"));
                menu.addSeparator();
                QAction* deleteAction = menu.addAction(tr("Delete"));
                QAction* chosen = menu.exec(view->viewport()->mapToGlobal(pos));
                if (chosen == editAction) {
                    emit editPoolRequested(id);
                } else if (chosen == deleteAction) {
                    emit deletePoolsRequested(QStringList{id});
                }
            });
    poolLayout->addWidget(poolTable_, 1);

    auto* addPoolButton = actionButton(poolBox, tr("Add Pool\u2026"), QStringLiteral("addPoolButton"),
                                       /*primary=*/true);
    connect(addPoolButton, &QPushButton::clicked, this, &ServersPoolsPage::addPoolRequested);
    editPoolButton_ = actionButton(poolBox, tr("Edit\u2026"), QStringLiteral("editPoolButton"));
    connect(editPoolButton_, &QPushButton::clicked, this, [this] {
        const QStringList ids = poolTable_->selectedIds();
        if (ids.size() == 1) emit editPoolRequested(ids.front());
    });
    deletePoolButton_ = actionButton(poolBox, tr("Delete"), QStringLiteral("deletePoolButton"));
    connect(deletePoolButton_, &QPushButton::clicked, this, [this] {
        const QStringList ids = poolTable_->selectedIds();
        if (!ids.isEmpty()) emit deletePoolsRequested(ids);
    });
    clearPoolButton_ = actionButton(poolBox, tr("Clear selection"),
                                    QStringLiteral("clearPoolSelectionButton"));
    connect(clearPoolButton_, &QPushButton::clicked, poolTable_, &SelectableTable::clearSelection);
    poolSelectionLabel_ = new QLabel(this);
    poolSelectionLabel_->setObjectName(QStringLiteral("poolSelectionCount"));
    poolLayout->addLayout(actionRow({addPoolButton, editPoolButton_, deletePoolButton_},
                                    {}, {clearPoolButton_}, poolSelectionLabel_));
    poolsLayout->addWidget(poolBox, 1);

    tabs_->addTab(serversPage, QIcon(QStringLiteral(":/icons/servers.svg")), tr("DNS Servers"));
    tabs_->addTab(poolsPage, QIcon(QStringLiteral(":/icons/rules.svg")), tr("Pools"));
    rulesPage_ = new RulesPage(tabs_);
    tabs_->addTab(rulesPage_, QIcon(QStringLiteral(":/icons/rules.svg")), tr("Rules"));
#ifdef NS9_PERSONAL_DNS
    auto* personal = new personal::PersonalPage(tabs_);
    personalPage_ = personal;
    connect(setup, &QPushButton::clicked, personal, [this, personal] {
        tabs_->setCurrentWidget(personal);
        personal->createServer();
    });
    tabs_->addTab(personal, QIcon(QStringLiteral(":/icons/servers.svg")), tr("Personal DNS Servers"));
    connect(personal, &personal::PersonalPage::addResolver, this, &ServersPoolsPage::addPersonalRequested);
#endif

    dnsCheckerPage_ = new DnsCheckerPage(tabs_);
    tabs_->addTab(dnsCheckerPage_, QIcon(QStringLiteral(":/icons/dns-checker.svg")), tr("DNS Checker"));

    updateActionState();
}

void ServersPoolsPage::showPersonalTab() {
    if (personalPage_) tabs_->setCurrentWidget(personalPage_);
}

void ServersPoolsPage::showDnsServersTab() {
    tabs_->setCurrentIndex(0);
}

void ServersPoolsPage::showPoolsTab() {
    tabs_->setCurrentIndex(1);
}

void ServersPoolsPage::showRulesTab() {
    tabs_->setCurrentIndex(2);
}

void ServersPoolsPage::showDnsCheckerTab() {
    if (dnsCheckerPage_) tabs_->setCurrentWidget(dnsCheckerPage_);
}

int ServersPoolsPage::currentTab() const {
    return tabs_->currentIndex();
}

RulesPage* ServersPoolsPage::rulesPage() const {
    return rulesPage_;
}

void ServersPoolsPage::setUpstreams(const std::vector<UpstreamConfig>& upstreams) {
    failedUpstreams_.clear();
    std::vector<SelectableRow> rows;
    rows.reserve(upstreams.size());
    for (const UpstreamConfig& up : upstreams) {
        const QString id = QString::fromStdString(up.name);
        rows.push_back({id,
                        {id, QString::fromStdString(up.type),
                         QString::fromStdString(up.address),
                         up.port != 0 ? QString::number(up.port) : tr("Default"),
                         ednsSummary(up.edns),
                         QCoreApplication::translate("OverviewPage", "Not tested")},
                        {QVariant(), QVariant(), QVariant(),
                         QVariant(static_cast<double>(up.port)), QVariant(), QVariant()},
                        failedUpstreams_.contains(id) ? RowStatus::Unresponsive : RowStatus::Normal});
    }
    upstreamTable_->setRows(rows);
    applyPoolStatuses();
    updateActionState();
}

void ServersPoolsPage::setPools(const std::vector<PoolConfig>& pools) {
    pools_ = pools;
    std::vector<SelectableRow> rows;
    rows.reserve(pools.size());
    for (const PoolConfig& pool : pools) {
        QStringList members;
        bool unresponsive = false;
        for (const auto& server : pool.servers) {
            const QString member = QString::fromStdString(server);
            members << member;
            if (failedUpstreams_.contains(member)) unresponsive = true;
        }
        rows.push_back({QString::fromStdString(pool.name),
                        {QString::fromStdString(pool.name), strategyLabel(pool),
                         members.join(QStringLiteral(", "))},
                        {QVariant(), QVariant(), QVariant()},
                        unresponsive ? RowStatus::Unresponsive : RowStatus::Normal});
    }
    poolTable_->setRows(rows);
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

QStringList ServersPoolsPage::selectedUpstreamIds() const {
    return upstreamTable_->selectedIds();
}

QStringList ServersPoolsPage::selectedPoolIds() const {
    return poolTable_->selectedIds();
}

void ServersPoolsPage::selectUpstream(const QString& id) {
    upstreamTable_->setSelectedIds({id});
}

void ServersPoolsPage::clearUpstreamSelection() {
    upstreamTable_->clearSelection();
}

void ServersPoolsPage::clearPoolSelection() {
    poolTable_->clearSelection();
}

void ServersPoolsPage::setUpstreamStatus(const QString& id, const QString& text, bool isFailure) {
    setUpstreamStatus(id, text, isFailure ? UpstreamStatusStyle::Failure : UpstreamStatusStyle::Success);
}

void ServersPoolsPage::setUpstreamStatus(const QString& id, const QString& text, UpstreamStatusStyle style) {
    if (style == UpstreamStatusStyle::Failure) {
        failedUpstreams_.insert(id);
        upstreamTable_->setRowStatus(id, RowStatus::Unresponsive);
    } else if (style == UpstreamStatusStyle::Success) {
        failedUpstreams_.remove(id);
        upstreamTable_->setRowStatus(id, RowStatus::Normal);
    }
    const QColor foreground = style == UpstreamStatusStyle::Failure ? Theme::danger()
                              : style == UpstreamStatusStyle::Success ? Theme::success()
                              : Theme::textMuted();
    upstreamTable_->setCellText(id, 5, text, foreground);
    applyPoolStatuses();
}

void ServersPoolsPage::setUpstreamActionMessage(const QString& message, bool error) {
    if (!upstreamActionMessage_) return;
    upstreamActionMessage_->setText(message);
    upstreamActionMessage_->setStyleSheet(
        QStringLiteral("color: %1;").arg((error ? Theme::danger() : Theme::textMuted()).name()));
    upstreamActionMessage_->setVisible(!message.isEmpty());
}

void ServersPoolsPage::applyPoolStatuses() {
    if (!poolTable_) return;
    for (const PoolConfig& pool : pools_) {
        bool unresponsive = false;
        for (const auto& server : pool.servers) {
            if (failedUpstreams_.contains(QString::fromStdString(server))) {
                unresponsive = true;
                break;
            }
        }
        poolTable_->setRowStatus(QString::fromStdString(pool.name),
                                  unresponsive ? RowStatus::Unresponsive : RowStatus::Normal);
    }
}

void ServersPoolsPage::updateActionState() {
    const int upstreams = upstreamTable_ ? upstreamTable_->selectedCount() : 0;
    editUpstreamButton_->setEnabled(upstreams == 1);
    deleteUpstreamButton_->setEnabled(upstreams >= 1);
    testUpstreamButton_->setEnabled(upstreams >= 1);
    clearUpstreamButton_->setEnabled(upstreams >= 1);
    upstreamSelectionLabel_->setText(tr("%n row(s) selected", nullptr, upstreams));

    const int pools = poolTable_ ? poolTable_->selectedCount() : 0;
    editPoolButton_->setEnabled(pools == 1);
    deletePoolButton_->setEnabled(pools >= 1);
    clearPoolButton_->setEnabled(pools >= 1);
    poolSelectionLabel_->setText(tr("%n row(s) selected", nullptr, pools));
}

bool ServersPoolsPage::runUpstreamDialog(UpstreamConfig& server, const std::string& testHostname) {
    ServerDialog dlg(server, this, testHostname);
    return dlg.exec() == QDialog::Accepted;
}

bool ServersPoolsPage::runPoolDialog(PoolConfig& pool, const std::vector<UpstreamConfig>& upstreams) {
    PoolDialog dlg(pool, upstreams, this);
    return dlg.exec() == QDialog::Accepted;
}

bool ServersPoolsPage::runPublicResolversDialog(Config& draft, const Config& saved,
                                                const std::function<void()>& onModified) {
    PublicResolversDialog dlg(draft, saved, this);
    connect(&dlg, &PublicResolversDialog::configurationModified, this,
            [onModified] {
                if (onModified) onModified();
            });
    dlg.exec();
    return true;
}

bool ServersPoolsPage::confirmDelete(const QString& title, int count) {
    return QMessageBox::question(this, title,
                                 QCoreApplication::translate("MainWindow", "Delete %n selected item(s)?", nullptr, count),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void ServersPoolsPage::showInfoBox(const QString& title, const QString& message) {
    QMessageBox box(QMessageBox::Information, title, message, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}
