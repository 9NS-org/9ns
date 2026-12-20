#pragma once

#include <QSortFilterProxyModel>
#include <QString>
class QueryLogFilterProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit QueryLogFilterProxyModel(QObject* parent = nullptr);

    void setDomainFilter(const QString& pattern);
    void setStatusFilter(const QString& status);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    QString domainPattern_;
    QString status_;
};
