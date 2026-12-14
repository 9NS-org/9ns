#pragma once

#include <QDialog>

#include "core/Resolver.h"

class QString;
class QTabWidget;
class QTreeWidgetItem;

class QueryDetailsDialog : public QDialog {
    Q_OBJECT

public:
    explicit QueryDetailsDialog(const ResolveEvent& event, QWidget* parent = nullptr);
    ~QueryDetailsDialog() override = default;

    static QString exportText(const ResolveEvent& event);

private:
    void populate(const ResolveEvent& event);
    void onExportClicked();
    static void populateSummary(QTreeWidgetItem* root, const ResolveEvent& event);

    static QWidget* createPacketPage(const dns::Bytes& packet, const QString& missingPacketMessage,
                                     QWidget* parent);
    static QString formatHexDump(const dns::Bytes& data);

    const ResolveEvent event_;
    QTabWidget* tabs_ = nullptr;
};
