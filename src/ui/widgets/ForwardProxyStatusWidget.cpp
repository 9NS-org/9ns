#include "ui/widgets/ForwardProxyStatusWidget.h"

#include <QCoreApplication>

ForwardProxyStatusWidget::ForwardProxyStatusWidget(QWidget* parent) : QLabel(parent) {
    setObjectName(QStringLiteral("forwardProxyStatus"));
    setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    setTextFormat(Qt::PlainText);
    setForwardProxy(false, false, false, 0);
}

void ForwardProxyStatusWidget::setForwardProxy(bool enabled, bool running, bool engineRunning,
                                                uint16_t port) {
    QString status;
    if (!enabled) {
        status = tr("Forward proxy: disabled");
    } else if (running) {
        status = QCoreApplication::translate("MainWindow", "Forward proxy: loopback port %1").arg(port);
    } else if (!engineRunning) {
        status = tr("Forward proxy: enabled (engine stopped)");
    } else {
        status = QCoreApplication::translate("MainWindow", "Forward proxy: failed (see Log)");
    }
    if (text() != status) setText(status);
}
