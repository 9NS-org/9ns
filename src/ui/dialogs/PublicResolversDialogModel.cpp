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
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QRunnable>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>
#include <QVBoxLayout>

#include "ui/widgets/Donate.h"
#include "ui/widgets/LatencyTable.h"
#include "web/PublicResolverCatalog.h"
#include "web/PublicResolverImport.h"
#include "ui/models/ResolverJobs.h"

namespace {

QString qstr(const std::string& s) {
    return QString::fromStdString(s);
}

}  // namespace
void PublicResolversDialog::populateTable() {
    auto selected = selectedItemIndices();
    std::sort(selected.begin(), selected.end());
    const QSignalBlocker blocker(table_);
    table_->clearSelection();
    table_->setSortingEnabled(false);
    table_->setRowCount(static_cast<int>(catalog_.visible().size()));
    for (int row = 0; row < static_cast<int>(catalog_.visible().size()); ++row) {
        const int itemIdx = catalog_.visible()[row];
        const auto& item = catalog_.items()[itemIdx];

        auto* nameItem = new QTableWidgetItem(qstr(item.name));
        nameItem->setData(Qt::UserRole, itemIdx);
        nameItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        nameItem->setCheckState(Qt::Unchecked);
        QFont f = nameItem->font();
        f.setBold(true);
        nameItem->setFont(f);
        table_->setItem(row, 0, nameItem);
        auto* protoItem = new QTableWidgetItem(item.protocol == "Invalid" ? tr("Invalid") : qstr(item.protocol));
        protoItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (item.protocol == "DoH") {
            protoItem->setForeground(QColor(0, 102, 204));
        } else if (item.protocol == "DNSCrypt") {
            protoItem->setForeground(QColor(0, 153, 76));
        } else {
            protoItem->setForeground(QColor(153, 51, 204));
        }
        table_->setItem(row, 1, protoItem);

        auto* dnssecItem = new QTableWidgetItem(item.dnssec ? tr("Yes") : QStringLiteral("-"));
        auto* noLogItem = new QTableWidgetItem(item.noLog ? tr("Yes") : QStringLiteral("-"));
        auto* noFilterItem = new QTableWidgetItem(item.noFilter ? tr("Yes") : QStringLiteral("-"));
        for (auto* cell : {dnssecItem, noLogItem, noFilterItem}) {
            cell->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        }
        table_->setItem(row, 2, dnssecItem);
        table_->setItem(row, 3, noLogItem);
        table_->setItem(row, 4, noFilterItem);

        auto* latencyItem = new LatencyTableWidgetItem(QStringLiteral("-"));
        latencyItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        latencyItem->setTextAlignment(Qt::AlignCenter);
        table_->setItem(row, 5, latencyItem);

        auto* descItem = new QTableWidgetItem(qstr(item.description));
        descItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        descItem->setToolTip(literalToolTip(qstr(item.stamp)));
        table_->setItem(row, 6, descItem);
    }

    table_->setSortingEnabled(true);
    QItemSelection visibleSelection;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto* nameItem = table_->item(row, 0);
        if (!nameItem ||
            !std::binary_search(selected.begin(), selected.end(), nameItem->data(Qt::UserRole).toInt())) {
            continue;
        }
        const auto index = table_->indexFromItem(nameItem);
        visibleSelection.select(index, index);
    }
    table_->selectionModel()->select(visibleSelection, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    statusLabel_->setText(
        tr("Showing %1 of %2 items (Total: %3 public resolvers, %4 relays)")
            .arg(catalog_.visible().size())
            .arg(catalog_.items().size())
            .arg(std::count_if(catalog_.items().begin(), catalog_.items().end(), [](const auto& it){ return it.protocol != "Relay" && it.protocol != "ODoH Relay" && it.protocol != "Invalid"; }))
            .arg(std::count_if(catalog_.items().begin(), catalog_.items().end(), [](const auto& it){ return it.protocol == "Relay" || it.protocol == "ODoH Relay"; })));

    onSelectionChanged();
}

std::vector<int> PublicResolversDialog::selectedItemIndices() const {
    std::vector<int> result;
    const auto selectedRanges = table_->selectedRanges();
    for (const auto& range : selectedRanges) {
        for (int r = range.topRow(); r <= range.bottomRow(); ++r) {
            if (auto* item = table_->item(r, 0)) {
                result.push_back(item->data(Qt::UserRole).toInt());
            }
        }
    }
    return result;
}

int PublicResolversDialog::rowForItem(int itemIndex) const {
    if (itemIndex < 0 || itemIndex >= static_cast<int>(catalog_.items().size())) return -1;
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto* nameItem = table_->item(row, 0);
        if (nameItem && nameItem->data(Qt::UserRole).toInt() == itemIndex) return row;
    }
    return -1;
}

void PublicResolversDialog::onSelectionChanged() {
    const QSignalBlocker blocker(table_);
    for (int row = 0; row < table_->rowCount(); ++row) {
        if (auto* name = table_->item(row, 0)) {
            const auto state = name->isSelected() ? Qt::Checked : Qt::Unchecked;
            if (name->checkState() != state) name->setCheckState(state);
        }
    }
    const auto indices = selectedItemIndices();
    const bool hasSel = !indices.empty();
    pingBtn_->setEnabled(hasSel);
    copyStampBtn_->setEnabled(indices.size() == 1);
    addServersBtn_->setEnabled(hasSel);
    createPoolBtn_->setEnabled(indices.size() >= 2);
}
