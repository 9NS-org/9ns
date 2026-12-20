#pragma once

#include <QString>

#include "core/wire/DnsMessage.h"

class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
namespace packetview {

QTreeWidget* createTree(QWidget* parent);
void addField(QTreeWidgetItem* parent, const QString& field, const QString& value);
void appendFields(QString& text, const QTreeWidgetItem& parent, int indent = 0);
void applyTreeFilter(QTreeWidget* tree, const QString& query);
void populateDecodedPacket(QTreeWidgetItem* tree, const dns::Bytes& packet);
QString formatHexDump(const dns::Bytes& data);
QWidget* createPacketPage(const dns::Bytes& packet, const QString& missingPacketMessage,
                          QWidget* parent);

}
