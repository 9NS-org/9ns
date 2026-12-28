#pragma once
#include <QWidget>
#include <functional>
#include "ui/models/DnsChecker.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class DnsCheckerPage : public QWidget {
    Q_OBJECT

public:
    explicit DnsCheckerPage(QWidget* parent = nullptr);
    ~DnsCheckerPage() override;

    void setEndpoint(const DnsChecker::Endpoint& endpoint);
    void setEndpointProvider(DnsChecker::EndpointProvider provider);
    DnsChecker* checker() const { return checker_; }
    void setExportPathProvider(std::function<QString()> provider);
    QVector<dnschecker::Answer> displayedRows() const;

public slots:
    void check();
    void exportCsv();

signals:
    void lookupFinished(const dnschecker::Result& result);

private:
    void clearResults();
    void showResult(const dnschecker::Result& result);
    void updateExportState();
    void setMessage(const QString& text, bool error);
    void copySelectedValues();

    DnsChecker* checker_ = nullptr;
    QLineEdit* input_ = nullptr;
    QPushButton* checkButton_ = nullptr;
    QPushButton* exportButton_ = nullptr;
    QLabel* hostLabel_ = nullptr;
    QLabel* resolverLabel_ = nullptr;
    QLabel* progressLabel_ = nullptr;
    QLabel* messageLabel_ = nullptr;
    QTableWidget* table_ = nullptr;
    std::function<QString()> exportPathProvider_;
    bool checking_ = false;
};
