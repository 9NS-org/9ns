#include "ui/dialogs/QueryDetailsDialog.h"

#include "ui/widgets/HelpButton.h"
#include "ui/widgets/PacketView.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QStringList>
#include <QStringView>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextOption>
#include <QSyntaxHighlighter>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

QueryDetailsDialog::QueryDetailsDialog(const ResolveEvent& event, QWidget* parent)
    : QDialog(parent), event_(event) {
    setWindowTitle(tr("DNS Query Inspector - ") + QString::fromStdString(event.queryName));
    resize(960, 620);
    setMinimumSize(720, 460);

    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    layout->addWidget(tabs_);

    auto* footer = new QHBoxLayout();
    auto* exportButton = new QPushButton(tr("Export…"), this);
    exportButton->setObjectName(QStringLiteral("exportInspectorButton"));
    exportButton->setToolTip(tr("Save this query's summary and packets as a text file"));
    exportButton->setAutoDefault(false);
    connect(exportButton, &QPushButton::clicked, this, &QueryDetailsDialog::onExportClicked);
    footer->addWidget(exportButton);
    footer->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footer->addWidget(buttons);
    layout->addLayout(footer);

    populate(event_);
    auto* help = new HelpButton(QString(), tabs_);
    tabs_->setCornerWidget(help);
    const auto updateHelp = [help](int index) {
        help->setHelpText(index == 0
            ? tr("Check how the query was handled, which server answered and how long it took.")
            : tr("Use the two search boxes to filter decoded fields and raw packet data separately."));
    };
    connect(tabs_, &QTabWidget::currentChanged, help, updateHelp);
    updateHelp(tabs_->currentIndex());
}

void QueryDetailsDialog::onExportClicked() {
    QString name = QString::fromStdString(event_.queryName);
    static const QRegularExpression unsafe(QStringLiteral(R"([\\/:*?"<>|\x00-\x1f])"));
    name.replace(unsafe, QStringLiteral("_"));
    QFileDialog dialog(this, tr("Export Query Details"), QString(), tr("Text Files (*.txt)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("txt"));
    dialog.selectFile(QStringLiteral("9ns-query-%1.txt").arg(name.left(100)));
    if (dialog.exec() != QDialog::Accepted) return;

    const QString path = dialog.selectedFiles().value(0);
    const QByteArray text = exportText(event_).toUtf8();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
        QMessageBox box(QMessageBox::Warning, tr("Export Failed"),
                        tr("Could not write %1").arg(path), QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.exec();
    }
}

QString QueryDetailsDialog::exportText(const ResolveEvent& event) {
    QString text = tr("DNS Query Inspector") + QStringLiteral("\n\n");
    QTreeWidgetItem summary;
    populateSummary(&summary, event);
    packetview::appendFields(text, summary);

    const auto appendPacket = [&text](const QString& title, const dns::Bytes& packet, const QString& missing) {
        text += QStringLiteral("\n%1 — %2\n").arg(title, tr("%1 bytes").arg(packet.size()));
        if (packet.empty()) {
            text += missing + QLatin1Char('\n');
            return;
        }
        QTreeWidgetItem fields;
        packetview::populateDecodedPacket(&fields, packet);
        packetview::appendFields(text, fields);
        text += QLatin1Char('\n') + packetview::formatHexDump(packet);
    };
    appendPacket(tr("Packet (Query)"), event.query, tr("(no query packet captured)"));
    appendPacket(tr("Packet (Response)"), event.response, tr("(no response packet captured)"));
    return text;
}

void QueryDetailsDialog::populateSummary(QTreeWidgetItem* eventItem, const ResolveEvent& event) {
    const auto localizedAction = [](const std::string& action) {
        if (action == "Resolved") return tr("Resolved");
        if (action == "Cached") return tr("Cached");
        if (action == "Blocked") return tr("Blocked");
        if (action == "Local") return tr("Local");
        if (action == "Error") return tr("Error");
        if (action == "Bogus") return tr("Bogus");
        return QString::fromStdString(action);
    };
    const auto localizedDnssecStatus = [](DnsSecStatus status) {
        switch (status) {
            case DnsSecStatus::Secure: return tr("Secure");
            case DnsSecStatus::Insecure: return tr("Insecure");
            case DnsSecStatus::Bogus: return tr("Bogus");
            case DnsSecStatus::Indeterminate: return tr("Indeterminate");
        }
        return tr("Unknown");
    };

    packetview::addField(eventItem, tr("Query Name"), QString::fromStdString(event.queryName));
    packetview::addField(eventItem, tr("Query Type"), QString::fromStdString(dns::typeName(event.queryType)));
    packetview::addField(eventItem, tr("Client IP"), QString::fromStdString(event.clientIp));
    packetview::addField(eventItem, tr("Target"), QString::fromStdString(event.target));
    packetview::addField(eventItem, tr("Server Used"), QString::fromStdString(event.usedServer));
    packetview::addField(eventItem, tr("Action"), localizedAction(event.action));
    packetview::addField(eventItem, tr("Latency"), tr("%1 ms").arg(event.latencyMs));
    packetview::addField(eventItem, tr("DNSSEC Status"), localizedDnssecStatus(event.dnssec));
    packetview::addField(eventItem, tr("Query Packet"), tr("%1 bytes").arg(event.query.size()));
    packetview::addField(eventItem, tr("Response Packet"), tr("%1 bytes").arg(event.response.size()));
    if (!event.response.empty()) {
        dns::ParsedMessage response;
        if (dns::parseMessage(event.response, response) && response.isResponse) {
            packetview::addField(eventItem, tr("Response Code"), QString::fromStdString(dns::rcodeName(response.rcode)));
        }
    }
}

void QueryDetailsDialog::populate(const ResolveEvent& event) {
    auto* summary = packetview::createTree(tabs_);
    auto* eventItem = new QTreeWidgetItem(summary, QStringList{tr("Event Summary"), QString()});
    populateSummary(eventItem, event);
    eventItem->setExpanded(true);
    tabs_->addTab(summary, tr("Summary"));

    tabs_->addTab(packetview::createPacketPage(event.query,
                                   tr("No query packet was captured for this event."), tabs_),
                  tr("Query (%1 bytes)").arg(event.query.size()));
    tabs_->addTab(packetview::createPacketPage(event.response,
                                   tr("No response packet was captured. The query may have been dropped or failed before an upstream reply."),
                                   tabs_),
                  tr("Response (%1 bytes)").arg(event.response.size()));
}
