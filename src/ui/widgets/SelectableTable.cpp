#include "ui/widgets/SelectableTable.h"
#include <QAbstractItemView>
#include <QBrush>
#include <QDateTime>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QShortcut>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QVBoxLayout>

#include "ui/theme/Theme.h"

CheckBoxHeader::CheckBoxHeader(Qt::Orientation orientation, QWidget* parent)
    : QHeaderView(orientation, parent) {
    setSectionsClickable(true);
    setAccessibleName(tr("Select all rows"));
}

void CheckBoxHeader::setCheckState(Qt::CheckState state) {
    if (checkState_ == state) return;
    checkState_ = state;
    viewport()->update();
}

bool CheckBoxHeader::inCheckArea(const QPoint& pos) const {
    const int section = logicalIndexAt(pos);
    if (section != 0) return false;
    const int start = sectionViewportPosition(0);
    const int p = orientation() == Qt::Horizontal ? pos.x() : pos.y();
    return p >= start + 4 && p <= start + sectionSize(0) - 4;
}

void CheckBoxHeader::paintSection(QPainter* painter, const QRect& rect, int logicalIndex) const {
    QHeaderView::paintSection(painter, rect, logicalIndex);
    if (logicalIndex != 0) return;
    QStyleOptionButton opt;
    opt.initFrom(this);
    const int box = qMin(16, rect.height() - 2);
    opt.rect = QRect(rect.x() + 6, rect.y() + (rect.height() - box) / 2, box, box);
    opt.state = QStyle::State_Enabled;
    if (checkState_ == Qt::Checked)
        opt.state |= QStyle::State_On;
    else if (checkState_ == Qt::PartiallyChecked)
        opt.state |= QStyle::State_NoChange;
    style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &opt, painter, this);
}

void CheckBoxHeader::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && inCheckArea(event->position().toPoint())) {
        checkPressed_ = true;
        emit checkClicked();
        event->accept();
        return;
    }
    QHeaderView::mousePressEvent(event);
}

void CheckBoxHeader::mouseReleaseEvent(QMouseEvent* event) {
    if (checkPressed_) {
        checkPressed_ = false;
        event->accept();
        return;
    }
    QHeaderView::mouseReleaseEvent(event);
}

int CheckBoxHeader::sectionAtBorder(const QPoint& pos) const {
    if (orientation() != Qt::Horizontal) return -1;
    for (int s = 0; s < count(); ++s) {
        const int border = sectionViewportPosition(s) + sectionSize(s);
        if (qAbs(pos.x() - border) <= 4) return s;
    }
    return -1;
}

void CheckBoxHeader::mouseMoveEvent(QMouseEvent* event) {
    if (sectionAtBorder(event->position().toPoint()) >= 0)
        setCursor(Qt::SplitHCursor);
    else
        unsetCursor();
    QHeaderView::mouseMoveEvent(event);
}

void CheckBoxHeader::mouseDoubleClickEvent(QMouseEvent* event) {
    const int section = sectionAtBorder(event->position().toPoint());
    if (event->button() == Qt::LeftButton && section >= 0) {
        emit sectionBorderDoubleClicked(section);
        event->accept();
        return;
    }
    QHeaderView::mouseDoubleClickEvent(event);
}

namespace {
class SortItem final : public QTableWidgetItem {
public:
    using QTableWidgetItem::QTableWidgetItem;

    bool operator<(const QTableWidgetItem& other) const override {
        const QVariant l = data(Qt::UserRole + 1), r = other.data(Qt::UserRole + 1);
        if (l.userType() == QMetaType::Double && r.userType() == QMetaType::Double)
            return l.toDouble() < r.toDouble();
        if (l.userType() == QMetaType::QDateTime && r.userType() == QMetaType::QDateTime)
            return l.toDateTime() < r.toDateTime();
        const QString a = l.toString(), b = r.toString();
        return QString::localeAwareCompare(a.toCaseFolded(), b.toCaseFolded()) < 0;
    }
};

class SelectableView final : public QTableWidget {
public:
    SelectableView(SelectableTable* owner, QWidget* parent)
        : QTableWidget(parent), owner_(owner) {}

    int contentWidth(int column) const { return sizeHintForColumn(column); }

private:
    bool onCheckBoxIndicator(QMouseEvent* event) const {
        const auto index = indexAt(event->position().toPoint());
        if (event->button() != Qt::LeftButton || !index.isValid() || index.column() != 0) return false;
        QStyleOptionViewItem opt;
        initViewItemOption(&opt);
        opt.rect = visualRect(index);
        opt.features |= QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
        return style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, this)
            .contains(event->position().toPoint());
    }

    void toggleRow(const QModelIndex& index) {
        const QString id = index.data(Qt::UserRole).toString();
        QStringList ids = owner_->selectedIds();
        if (ids.contains(id)) ids.removeAll(id);
        else ids.append(id);
        owner_->setSelectedIds(ids);
        anchor_ = index;
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    }

    void rangeSelect(const QModelIndex& index) {
        const int anchorRow = anchor_.isValid() ? anchor_.row() : index.row();
        const int first = qMin(anchorRow, index.row());
        const int last = qMax(anchorRow, index.row());
        QStringList ids;
        for (int r = first; r <= last; ++r)
            ids << item(r, 0)->data(Qt::UserRole).toString();
        owner_->setSelectedIds(ids);
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    }

    void mousePressEvent(QMouseEvent* event) override {
        const QModelIndex index = indexAt(event->position().toPoint());
        const bool onCheck = onCheckBoxIndicator(event);
        if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier)) {
            checking_ = true;
            if (index.isValid()) rangeSelect(index);
            return;
        }
        if (onCheck) {
            checking_ = true;
            toggleRow(index);
            return;
        }
        checking_ = false;
        if (index.isValid()) anchor_ = index;
        QTableWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (checking_) {
            checking_ = false;
            return;
        }
        QTableWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (onCheckBoxIndicator(event)) {
            checking_ = true;
            return;
        }
        QTableWidget::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape) {
            owner_->clearSelection();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Space && currentIndex().isValid()) {
            toggleRow(currentIndex());
            event->accept();
            return;
        }
        QTableWidget::keyPressEvent(event);
    }

    SelectableTable* owner_;
    QPersistentModelIndex anchor_;
    bool checking_ = false;
};

}  // namespace

SelectableTable::SelectableTable(QString settingsKey, QString accessibleName, QWidget* parent)
    : QWidget(parent), settingsKey_(std::move(settingsKey)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    table_ = new SelectableView(this, this);
    header_ = new CheckBoxHeader(Qt::Horizontal, table_);
    table_->setHorizontalHeader(header_);
    table_->setAccessibleName(accessibleName);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    header_->setSectionResizeMode(QHeaderView::Interactive);
    header_->setMinimumSectionSize(72);
    header_->setSectionsMovable(true);
    connect(header_, &QHeaderView::sectionResized, this, [this] {
        if (!restoring_) hasSavedColumnState_ = true;
        saveColumnState();
    });
    connect(header_, &QHeaderView::sectionMoved, this, [this] {
        if (!restoring_) hasSavedColumnState_ = true;
        saveColumnState();
    });
    connect(header_, &CheckBoxHeader::sectionBorderDoubleClicked, this, [this](int section) {
        header_->resizeSection(section, qBound(72, columnContentWidth(section), 400));
    });
    table_->setSortingEnabled(true);
    header_->setSortIndicatorShown(true);
    header_->setSortIndicator(-1, Qt::AscendingOrder);
    connect(header_, &QHeaderView::sortIndicatorChanged, this, [this](int section, Qt::SortOrder order) {
        if (!table_->model()) return;
        const auto setDescription = [this](int column, const QString& text) {
            if (!table_->model()->setHeaderData(column, Qt::Horizontal, text,
                                                Qt::AccessibleDescriptionRole)) {
                if (auto* item = table_->horizontalHeaderItem(column))
                    item->setData(Qt::AccessibleDescriptionRole, text);
            }
        };
        for (int c = 0; c < table_->columnCount(); ++c) setDescription(c, QString());
        if (section < 0) return;
        setDescription(section, order == Qt::AscendingOrder ? tr("sorted ascending")
                                                           : tr("sorted descending"));
    });
    if (!Theme::isHighContrast()) {
        table_->setStyleSheet(QStringLiteral(
            "QTableWidget::indicator:checked { image: url(:/icons/resolver-checked.svg); }"
            "QTableWidget::indicator:unchecked { image: none; }"));
    }
    layout->addWidget(table_);
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this] { pullSelectionFromView(); });
    connect(table_, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex& index) {
        emit rowActivated(index.data(Qt::UserRole).toString());
    });
    connect(header_, &CheckBoxHeader::checkClicked, this, [this] {
        const bool all = table_->rowCount() > 0 && selectedIds().size() == table_->rowCount();
        if (all) {
            clearSelection();
        } else {
            QStringList ids;
            for (const QString& id : ids_) ids << id;
            setSelectedIds(ids);
        }
        emit headerCheckToggled(!all);
    });
    selectAllShortcut_ = new QShortcut(QKeySequence::SelectAll, table_, nullptr, nullptr,
                                       Qt::WidgetWithChildrenShortcut);
    connect(selectAllShortcut_, &QShortcut::activated, this, [this] {
        QStringList all;
        for (const QString& id : ids_) all << id;
        setSelectedIds(all);
    });

    restoreColumnState();
}

void SelectableTable::setColumns(std::vector<Column> columns) {
    columns_ = std::move(columns);
    QStringList labels{QString()};
    for (const Column& column : columns_) labels << column.title;
    table_->setColumnCount(static_cast<int>(labels.size()));
    table_->setHorizontalHeaderLabels(labels);
    restoreColumnState();
}

void SelectableTable::setRows(const std::vector<SelectableRow>& rows) {
    const bool sorting = table_->isSortingEnabled();
    table_->setSortingEnabled(false);
    syncing_ = true;
    table_->setRowCount(0);
    ids_.clear();
    table_->setRowCount(static_cast<int>(rows.size()));
    for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
        const SelectableRow& row = rows[static_cast<size_t>(r)];
        ids_.append(row.id);
        const QBrush foreground =
            row.status == RowStatus::Unresponsive ? QBrush(Theme::danger()) : QBrush();
        for (int c = 0; c < table_->columnCount(); ++c) {
            auto* item = new SortItem;
            item->setData(Qt::UserRole, row.id);
            const Column* column =
                c >= 1 && c - 1 < static_cast<int>(columns_.size()) ? &columns_[static_cast<size_t>(c - 1)]
                                                                   : nullptr;
            if (c == 0) {
                item->setCheckState(selectedIds_.contains(row.id) ? Qt::Checked : Qt::Unchecked);
                item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
            } else if (c - 1 < row.cells.size()) {
                item->setText(row.cells[c - 1]);
                QVariant key;
                if (c - 1 < static_cast<int>(row.sortKeys.size())) {
                    key = row.sortKeys[static_cast<size_t>(c - 1)];
                    if (key.userType() == QMetaType::QString && key.toString().isEmpty()) key = QVariant();
                }
                if (!key.isValid() && column && column->date) {
                    const QDateTime date = QDateTime::fromString(item->text(), Qt::ISODate);
                    if (date.isValid()) key = date;
                }
                if (!key.isValid()) key = item->text();
                item->setData(Qt::UserRole + 1, key);
                if (foreground.style() != Qt::NoBrush) item->setForeground(foreground);
            }
            table_->setItem(r, c, item);
        }
    }
    for (auto it = selectedIds_.begin(); it != selectedIds_.end();)
        it = ids_.contains(*it) ? std::next(it) : selectedIds_.erase(it);
    table_->setSortingEnabled(sorting);
    syncing_ = false;
    updateHeaderCheckState();
    if (!hasSavedColumnState_) autoFitColumns();
}

QStringList SelectableTable::selectedIds() const {
    QStringList out;
    for (int r = 0; r < table_->rowCount(); ++r) {
        const QString id = table_->item(r, 0)->data(Qt::UserRole).toString();
        if (selectedIds_.contains(id)) out << id;
    }
    return out;
}

void SelectableTable::setSelectedIds(const QStringList& ids) {
    selectedIds_.clear();
    for (const QString& id : ids)
        if (ids_.contains(id)) selectedIds_.insert(id);
    applySelection();
    emit selectionChanged(selectedIds());
}

void SelectableTable::clearSelection() {
    selectedIds_.clear();
    applySelection();
    emit selectionChanged(QStringList());
}

int SelectableTable::selectedCount() const {
    return static_cast<int>(selectedIds().size());
}

void SelectableTable::setCellText(const QString& id, int dataColumn, const QString& text,
                                  const QColor& foreground) {
    for (int r = 0; r < table_->rowCount(); ++r) {
        if (table_->item(r, 0)->data(Qt::UserRole).toString() != id) continue;
        if (auto* item = table_->item(r, dataColumn + 1)) {
            item->setText(text);
            if (foreground.isValid()) item->setForeground(foreground);
        }
        return;
    }
}

void SelectableTable::setRowStatus(const QString& id, RowStatus status) {
    for (int r = 0; r < table_->rowCount(); ++r) {
        if (table_->item(r, 0)->data(Qt::UserRole).toString() != id) continue;
        const QBrush foreground =
            status == RowStatus::Unresponsive ? QBrush(Theme::danger()) : QBrush();
        for (int c = 1; c < table_->columnCount(); ++c) {
            if (auto* item = table_->item(r, c)) item->setForeground(foreground);
        }
        return;
    }
}

void SelectableTable::applySelection() {
    syncing_ = true;
    table_->clearSelection();
    for (int r = 0; r < table_->rowCount(); ++r) {
        auto* check = table_->item(r, 0);
        const bool on = selectedIds_.contains(check->data(Qt::UserRole).toString());
        check->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        if (on)
            table_->selectionModel()->select(table_->model()->index(r, 0),
                                             QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    syncing_ = false;
    updateHeaderCheckState();
}

void SelectableTable::pullSelectionFromView() {
    if (syncing_) return;
    selectedIds_.clear();
    for (const QModelIndex& index : table_->selectionModel()->selectedRows())
        selectedIds_.insert(index.data(Qt::UserRole).toString());
    syncing_ = true;
    for (int r = 0; r < table_->rowCount(); ++r) {
        auto* check = table_->item(r, 0);
        check->setCheckState(selectedIds_.contains(check->data(Qt::UserRole).toString())
                                 ? Qt::Checked
                                 : Qt::Unchecked);
    }
    syncing_ = false;
    updateHeaderCheckState();
    emit selectionChanged(selectedIds());
}

void SelectableTable::updateHeaderCheckState() {
    const int total = table_->rowCount();
    const int selected = selectedIds().size();
    Qt::CheckState state = Qt::Unchecked;
    QString description;
    if (total > 0 && selected == total) {
        state = Qt::Checked;
        description = tr("All rows selected");
    } else if (selected > 0) {
        state = Qt::PartiallyChecked;
        description = tr("%n row(s) selected", nullptr, selected);
    } else {
        description = tr("No rows selected");
    }
    header_->setCheckState(state);
    header_->setAccessibleDescription(description);
}

int SelectableTable::columnContentWidth(int tableColumn) const {
    return static_cast<SelectableView*>(table_)->contentWidth(tableColumn);
}

void SelectableTable::restoreColumnState() {
    if (table_->columnCount() == 0) return;
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("9NS"),
                       QStringLiteral("9NS"));
    restoring_ = true;
    const QVariantList widths =
        settings.value(settingsKey_ + QStringLiteral("/widths")).toList();
    hasSavedColumnState_ = widths.size() == table_->columnCount();
    if (hasSavedColumnState_) {
        for (int i = 0; i < widths.size(); ++i) table_->setColumnWidth(i, widths[i].toInt());
    }
    const QVariantList order = settings.value(settingsKey_ + QStringLiteral("/order")).toList();
    if (order.size() == table_->columnCount()) {
        for (int v = 0; v < order.size(); ++v)
            header_->moveSection(header_->visualIndex(order[v].toInt()), v);
    }
    restoring_ = false;
}

void SelectableTable::autoFitColumns() {
    if (table_->columnCount() == 0) return;
    restoring_ = true;
    for (int i = 0; i < table_->columnCount(); ++i) {
        const int content = i == 0 ? 28 : columnContentWidth(i);
        header_->resizeSection(i, qBound(72, content, 400));
    }
    restoring_ = false;
}

void SelectableTable::saveColumnState() const {
    if (restoring_ || table_->columnCount() == 0) return;
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("9NS"),
                       QStringLiteral("9NS"));
    QVariantList widths;
    for (int i = 0; i < table_->columnCount(); ++i) widths << table_->columnWidth(i);
    QVariantList order;
    for (int v = 0; v < table_->columnCount(); ++v) order << header_->logicalIndex(v);
    settings.setValue(settingsKey_ + QStringLiteral("/widths"), widths);
    settings.setValue(settingsKey_ + QStringLiteral("/order"), order);
}

SelectableTable::~SelectableTable() {
    saveColumnState();
}
