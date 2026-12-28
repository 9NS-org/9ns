#include "ui/models/DnsCheckerCsv.h"

namespace dnschecker {

QString csvHeader() {
    return QStringLiteral("Name,Type,TTL,Value");
}

QString csvField(const QString& value) {
    QString out = value;
    if (!out.isEmpty()) {
        const QChar first = out.front();
        if (first == QLatin1Char('=') || first == QLatin1Char('+') || first == QLatin1Char('-') ||
            first == QLatin1Char('@') || first == QLatin1Char('\t') || first == QLatin1Char('\r')) {
            out.prepend(QLatin1Char('\''));
        }
    }
    if (out.contains(QLatin1Char(',')) || out.contains(QLatin1Char('"')) ||
        out.contains(QLatin1Char('\n')) || out.contains(QLatin1Char('\r'))) {
        out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        out = QLatin1Char('"') + out + QLatin1Char('"');
    }
    return out;
}

QByteArray serializeCsv(const QVector<Answer>& rows) {
    QString out = csvHeader() + QStringLiteral("\r\n");
    for (const Answer& row : rows) {
        out += csvField(row.name);
        out += QLatin1Char(',');
        out += csvField(row.type);
        out += QLatin1Char(',');
        out += QString::number(row.ttl);
        out += QLatin1Char(',');
        out += csvField(row.value);
        out += QStringLiteral("\r\n");
    }
    return out.toUtf8();
}

}
