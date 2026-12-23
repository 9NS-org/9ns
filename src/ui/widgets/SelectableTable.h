#pragma once
#include <QColor>
#include <QHeaderView>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QWidget>
#include <vector>

class QTableWidget;
class QShortcut;

enum class RowStatus {
    Normal,
    Unresponsive,
};

struct SelectableRow {
    QString id; 
    QStringList cells;
    std::vector<QVariant> sortKeys;
    RowStatus status = RowStatus::Normal;
};


class CheckBoxHeader final : public QHeaderView {
    Q_OBJECT

public:
    explicit CheckBoxHeader(Qt::Orientation orientation, QWidget* parent = nullptr);

    Qt::CheckState checkState() const { return checkState_; }
    void setCheckState(Qt::CheckState state);

signals:
    void checkClicked();
    void sectionBorderDoubleClicked(int section);

protected:
    void paintSection(QPainter* painter, const QRect& rect, int logicalIndex) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    bool inCheckArea(const QPoint& pos) const;
    int sectionAtBorder(const QPoint& pos) const;

    Qt::CheckState checkState_ = Qt::Unchecked;
    bool checkPressed_ = false;
};

class SelectableTable : public QWidget {
    Q_OBJECT

public:
    struct Column {
        QString title;
        bool numeric = false;
        bool date = false;
        bool sortable = true;
    };

    SelectableTable(QString settingsKey, QString accessibleName, QWidget* parent = nullptr);
    ~SelectableTable() override;

    void setColumns(std::vector<Column> columns);
    void setRows(const std::vector<SelectableRow>& rows);

    QStringList selectedIds() const;
    void setSelectedIds(const QStringList& ids);
    void clearSelection();
    int selectedCount() const;
    void setCellText(const QString& id, int dataColumn, const QString& text,
                     const QColor& foreground = QColor());
    void setRowStatus(const QString& id, RowStatus status);

    QTableWidget* tableWidget() const { return table_; }
    int columnContentWidth(int tableColumn) const;

signals:
    void selectionChanged(const QStringList& ids);
    void rowActivated(const QString& id);
    void headerCheckToggled(bool allChecked);

private:
    void applySelection();
    void pullSelectionFromView();
    void updateHeaderCheckState();
    void restoreColumnState();
    void saveColumnState() const;
    void autoFitColumns();

    QTableWidget* table_ = nullptr;
    CheckBoxHeader* header_ = nullptr;
    QShortcut* selectAllShortcut_ = nullptr;
    QString settingsKey_;
    std::vector<Column> columns_;
    QStringList ids_;
    QSet<QString> selectedIds_;
    bool syncing_ = false;
    bool restoring_ = false;
    bool hasSavedColumnState_ = false;
};
