#include "ui/shell/StatusPresenter.h"

#include <QCoreApplication>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSizePolicy>
#include <QStatusBar>
#include <QTimer>

#include "ui/shell/ServiceStatus.h"
#include "ui/theme/Theme.h"
#include "ui/widgets/ForwardProxyStatusWidget.h"
#include "ui/widgets/QueryMetricsStrip.h"
#include "ui/widgets/StatusMetricsWidget.h"

StatusPresenter::StatusPresenter(QStatusBar* bar, QWidget* dialogParent) : parent_(dialogParent) {
    footerServiceLabel_ = new QLabel(parent_);
    footerServiceLabel_->setObjectName(QStringLiteral("footerServiceStatus"));
    footerServiceLabel_->setTextFormat(Qt::PlainText);
    footerServiceLabel_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    footerServiceLabel_->setVisible(false);
    proxyWidget_ = new ForwardProxyStatusWidget(parent_);
    footerMessageLabel_ = new QLabel(parent_);
    footerMessageLabel_->setTextFormat(Qt::PlainText);
    footerMessageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footerMessageTimer_ = new QTimer(parent_);
    footerMessageTimer_->setSingleShot(true);
    QObject::connect(footerMessageTimer_, &QTimer::timeout, footerMessageLabel_, &QLabel::clear);
    footerMetricsWidget_ = new StatusMetricsWidget(parent_);
    bar->addPermanentWidget(footerServiceLabel_);
    bar->addPermanentWidget(proxyWidget_);
    bar->addPermanentWidget(footerMessageLabel_, 1);
    bar->addPermanentWidget(footerMetricsWidget_);
}

void StatusPresenter::updateForwardProxyStatus(bool savedProxyEnabled) {
    const bool running = state.running;
    const bool proxyEnabled = running ? state.forwardProxyEnabled : savedProxyEnabled;
    proxyWidget_->setForwardProxy(proxyEnabled, state.forwardProxyRunning, running,
                                   state.forwardProxyPort);
}

void StatusPresenter::setQueryLogActive(bool active) {
    footerMetricsWidget_->setVisible(!active);
}

void StatusPresenter::updateMetrics(uint64_t hits, uint64_t misses,
                                     bool savedProxyEnabled) {
    updateForwardProxyStatus(savedProxyEnabled);
    const uint64_t total = hits + misses;
    const double hitRate = total ? (static_cast<double>(hits) / total * 100.0) : 0.0;
    const uint64_t qps = totalQueries_ >= lastSecondQueries_ ? (totalQueries_ - lastSecondQueries_) : 0;
    lastSecondQueries_ = totalQueries_;
    footerMetricsWidget_->setMetrics(totalQueries_, blockedQueries_, qps, hitRate);
    if (queryMetrics_) queryMetrics_->setMetrics(totalQueries_, blockedQueries_, qps, hitRate);
}

void StatusPresenter::showError(const QString& message) {
    // Messages embed untrusted config text (load errors, names, paths); show
    // them literally instead of letting Qt interpret rich text.
    QMessageBox box(QMessageBox::Critical, QCoreApplication::translate("MainWindow", "Error"), message, QMessageBox::Ok, parent_);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

// Information box that renders `message` literally: it may embed untrusted
// query-derived text (domains, paths) that must not become rich text.
void StatusPresenter::showPlainInfo(const QString& title, const QString& message) {
    QMessageBox box(QMessageBox::Information, title, message, QMessageBox::Ok, parent_);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

void StatusPresenter::setServiceStatus(const ServiceStatus& status) {
    serviceRunning_ = status.queryOk && status.running;
    updateEmptyHint();
    if (!footerServiceLabel_) return;
    const QString displayText =
        status.footerText +
        (status.running
             ? QCoreApplication::translate("MainWindow", " (Engine inapp unavailable)")
             : QString());
    footerServiceLabel_->setText(displayText);
    footerServiceLabel_->setToolTip(status.summary);
    footerServiceLabel_->setAccessibleName(displayText);
    QColor color = Theme::textMuted();
    if (!status.queryOk) {
        color = Theme::danger();
    } else if (status.running) {
        color = Theme::success();
    } else if (status.state == ServiceStatus::State::NotInstalled) {
        color = Theme::textMuted();
    } else if (status.autostartEnabled) {
        color = Theme::warning();
    }
    footerServiceLabel_->setStyleSheet(
        QStringLiteral("color: %1; font-weight: 600;").arg(color.name()));
    footerServiceLabel_->setVisible(!displayText.isEmpty());
}

void StatusPresenter::showStatus(const QString& message) {
    // Non-modal feedback: the user can keep working while the note is up.
    footerMessageLabel_->setText(message);
    footerMessageTimer_->start(5000);
}

void StatusPresenter::updateEmptyHint() {
    if (!emptyHint_) return;
    QString hint;
    if (!state.running && serviceRunning_) {
        hint = QCoreApplication::translate("MainWindow", "Stop the background service before starting the desktop DNS engine. Both cannot run simultaneously as they use the same DNS listener port.");
    } else if (!state.running) {
        hint = QCoreApplication::translate("MainWindow", "Click Start Engine to record new DNS queries.");
#ifdef _WIN32
    } else if (!state.systemDnsActive) {
        if (state.port != 53) {
            hint = QCoreApplication::translate("MainWindow", "Listening on port %1. Windows system DNS requires port 53.").arg(state.port);
        } else if (state.systemDnsConfigured) {
            hint = QCoreApplication::translate("MainWindow", "Windows DNS setup failed. Check Log for details.");
        } else {
            hint = QCoreApplication::translate("MainWindow", "For Windows queries, enable system DNS in Settings → DNS and restart the engine.");
        }
#endif
    }
    emptyHint_(hint);
}

void StatusPresenter::renderState(const ViewState& view) {
    state = view;
    updateForwardProxyStatus(state.savedProxyEnabled);
    updateEmptyHint();
    const bool running = state.running;
    if (toggleBtn_) {
        toggleBtn_->setText(running ? QCoreApplication::translate("MainWindow", "Stop Engine")
                                    : QCoreApplication::translate("MainWindow", "Start Engine"));
        toggleBtn_->setIcon(running ? QIcon(QStringLiteral(":/icons/stop.svg")) : QIcon());
        Theme::setState(toggleBtn_, running ? "running" : "stopped");
    }
    // Forward proxy details have their own permanent footer field.
    if (statusBadge_) {
        if (!running) {
            statusBadge_->setText(QCoreApplication::translate("MainWindow", "○ Protection Stopped"));
            Theme::setState(statusBadge_, "stopped");
        } else if (state.systemDnsActive) {
            statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1 | System DNS").arg(state.port));
            Theme::setState(statusBadge_, "system");
        } else if (state.systemDnsConfigured) {
            statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1 | Manual DNS").arg(state.port));
            Theme::setState(statusBadge_, "manual");
        } else {
            statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1").arg(state.port));
            Theme::setState(statusBadge_, "active");
        }
    }
    if (!running) {
        // Running-only metrics must not survive a stop and look like live data.
        totalQueries_ = 0;
        blockedQueries_ = 0;
        lastSecondQueries_ = 0;
        updateMetrics(state.cacheHits, state.cacheMisses, state.savedProxyEnabled);
    }
}
