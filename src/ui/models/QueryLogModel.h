#pragma once
#include <deque>
#include <optional>
#include <QAbstractTableModel>
#include <QDateTime>
#include <QString>
#include "core/resolver/Resolver.h"

class QueryLogModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColTime = 0,
        ColClient,
        ColDomain,
        ColType,
        ColTarget,
        ColAction,
        ColRcode,
        ColLatency,
        ColDnsSec,
        ColCount
    };

    enum SortRole {
        SortTimestamp = Qt::UserRole + 1,
        SortLatency,
    };
    enum FilterRole {
        ActionFilterRole = Qt::UserRole + 3,
    };

    explicit QueryLogModel(QObject* parent = nullptr, size_t maxEntries = 5000);
    ~QueryLogModel() override = default;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    void addEvent(const ResolveEvent& event);
    void clear();
    std::optional<ResolveEvent> snapshot(int row) const;

private:
    struct Entry {
        ResolveEvent event;
        QDateTime receivedAt;
    };

    size_t maxEntries_;
    std::deque<Entry> events_;
};
