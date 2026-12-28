#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>
#include "ui/models/DnsChecker.h"

namespace dnschecker {
QString csvHeader();
QString csvField(const QString& value);
QByteArray serializeCsv(const QVector<Answer>& rows);

}
