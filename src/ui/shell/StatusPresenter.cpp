// Status presentation moved verbatim from MainWindow.cpp (P7).
// Translation strings keep the "MainWindow" context byte-identical.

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

void StatusPresenter::updateMetrics(uint64_t hits, uint64_t misses,
                                     bool savedProxyEnabled) {
    updateForwardProxyStatus(savedProxyEnabled);
    double hitRate = -1.0;
    {
        const uint64_t total = hits + misses;
        hitRate = (total > 0) ? (static_cast<double>(hits) / total * 100.0) : 0.0;
    }
    const uint64_t qps = totalQueries_ >= lastSecondQueries_ ? (totalQueries_ - lastSecondQueries_) : 0;
    lastSecondQueries_ = totalQueries_;
    footerMetricsWidget_->setMetrics(totalQueries_, blockedQueries_, qps,
                                     hitRate < 0 ? 0.0 : hitRate);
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
    if (!footerServiceLabel_) return;
    footerServiceLabel_->setText(status.footerText);
    footerServiceLabel_->setToolTip(status.summary);
    footerServiceLabel_->setAccessibleName(status.footerText);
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
    footerServiceLabel_->setVisible(!status.footerText.isEmpty());
}

void StatusPresenter::showStatus(const QString& message) {
    // Non-modal feedback: the user can keep working while the note is up.
    footerMessageLabel_->setText(message);
    footerMessageTimer_->start(5000);
}

void StatusPresenter::renderState(const ViewState& view) {
    state = view;
    updateForwardProxyStatus(state.savedProxyEnabled);
    const bool running = state.running;
    QString hint;
    if (!running) {
        hint = QCoreApplication::translate("MainWindow", "Click Start Engine to record new DNS queries.");
    } else if (!state.systemDnsActive) {
        if (state.port != 53) {
            hint = QCoreApplication::translate("MainWindow", "Listening on port %1. Windows system DNS requires port 53.").arg(state.port);
        } else if (state.systemDnsConfigured) {
            hint = QCoreApplication::translate("MainWindow", "Windows DNS setup failed. Check Log for details.");
        } else {
            hint = QCoreApplication::translate("MainWindow", "For Windows queries, enable system DNS in Settings → DNS and restart the engine.");
        }
    }
    if (emptyHint_) emptyHint_(hint);

    if (running) {
        if (toggleBtn_) {
            toggleBtn_->setText(QCoreApplication::translate("MainWindow", "Stop Engine"));
            toggleBtn_->setIcon(QIcon(QStringLiteral(":/icons/stop.svg")));
            toggleBtn_->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background-color: #FEF2F2;"
                "  color: #991B1B;"
                "  border: 1px solid #FECACA;"
                "  border-radius: 6px;"
                "  padding: 6px 14px;"
                "  font-weight: bold;"
                "}"
                "QPushButton:hover {"
                "  background-color: #FEE2E2;"
                "}"
            ));
        }

        if (statusBadge_) {
            if (state.systemDnsActive) {
                statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1 | System DNS").arg(state.port));
                statusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #ECFDF5; color: #065F46; border: 1px solid #A7F3D0; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            } else if (state.systemDnsConfigured) {
                statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1 | Manual DNS").arg(state.port));
                statusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #FFFBEB; color: #92400E; border: 1px solid #FDE68A; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            } else {
                statusBadge_->setText(QCoreApplication::translate("MainWindow", "● Active — Port %1").arg(state.port));
                statusBadge_->setStyleSheet(QStringLiteral(
                    "background-color: #EFF6FF; color: #1D4ED8; border: 1px solid #BFDBFE; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
                ));
            }
        }

        if (state.forwardProxyEnabled) {
            const QString forwardStatus = state.forwardProxyRunning
                ? QCoreApplication::translate("MainWindow", "Forward proxy: loopback port %1").arg(state.forwardProxyPort)
                : QCoreApplication::translate("MainWindow", "Forward proxy: failed (see Log)");
            if (statusBadge_) statusBadge_->setText(statusBadge_->text() + QStringLiteral(" | ") + forwardStatus);
        }
        // tray icon rendering lives in TrayLifecycle::setRunning
    } else {
        if (toggleBtn_) {
            toggleBtn_->setText(QCoreApplication::translate("MainWindow", "Start Engine"));
            toggleBtn_->setIcon(QIcon(QStringLiteral(":/icons/start.svg")));
            toggleBtn_->setStyleSheet(QStringLiteral(
                "QPushButton {"
                "  background-color: #0D9488;"
                "  color: #FFFFFF;"
                "  border: none;"
                "  border-radius: 6px;"
                "  padding: 6px 14px;"
                "  font-weight: bold;"
                "}"
                "QPushButton:hover {"
                "  background-color: #0F766E;"
                "}"
            ));
        }

        if (statusBadge_) {
            statusBadge_->setText(QCoreApplication::translate("MainWindow", "○ Protection Stopped"));
            statusBadge_->setStyleSheet(QStringLiteral(
                "background-color: #F1F5F9; color: #64748B; border: 1px solid #E2E8F0; border-radius: 12px; padding: 4px 12px; font-weight: bold; font-size: 12px;"
            ));
        }

        // tray icon rendering lives in TrayLifecycle::setRunning
        // Running-only metrics must not survive a stop and look like live data.
        totalQueries_ = 0;
        blockedQueries_ = 0;
        lastSecondQueries_ = 0;
        updateMetrics(state.cacheHits, state.cacheMisses, state.savedProxyEnabled);
    }
}
