#pragma once

#include <QWidget>

#include "core/resolver/Resolver.h"

class QAbstractItemModel;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSortFilterProxyModel;
class QStackedLayout;
class QTableView;
class QueryMetricsStrip;

// Live query log: labeled domain search, status filter, stable-time rows and
// selected-query inspection. Display only — MainWindow owns the model and the
// Engine, and handles persistence.
class QueryLogPage : public QWidget {
    Q_OBJECT

public:
    explicit QueryLogPage(QWidget* parent = nullptr);

    // The model must outlive the page. `proxy` is the filtering/sorting proxy
    // the page drives; MainWindow routes inspection through it.
    void setModels(QAbstractItemModel* source, QSortFilterProxyModel* proxy);
    void runInspectDialog(const ResolveEvent& event);
    void focusSearch();
    void setEmptyHint(const QString& hint);
    QueryMetricsStrip* metrics() const { return metrics_; }

    // Row currently selected in the view, or -1.
    int selectedSourceRow() const;
    void setLogDisplayEnabled(bool enabled);

signals:
    void searchChanged(const QString& pattern);
    void statusFilterChanged(const QString& status);
    void inspectRequested(const ResolveEvent& event);
    void addToCurrentRuleRequested(const QString& domain);
    void addToRuleRequested(const QString& domain);
    void blockDomainRequested(const QString& domain);
    void bypassDomainRequested(const QString& domain);
    void clearRequested();

private:
    QWidget* buildEmptyState();
    void updateEmptyState();
    void inspectIndex(const QModelIndex& index);

    QueryMetricsStrip* metrics_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QComboBox* statusFilter_ = nullptr;
    QTableView* tableView_ = nullptr;
    QWidget* emptyState_ = nullptr;
    QLabel* emptyLabel_ = nullptr;
    QLabel* emptyHint_ = nullptr;
    QPushButton* resetFilters_ = nullptr;
    QPushButton* clearButton_ = nullptr;
    QStackedLayout* contentStack_ = nullptr;
    QAbstractItemModel* source_ = nullptr;
    QSortFilterProxyModel* proxy_ = nullptr;
    bool logDisplayEnabled_ = true;
};
