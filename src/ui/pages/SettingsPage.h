#pragma once

#include <QString>
#include <QWidget>

#include "core/config/Config.h"

class QCheckBox;
class QComboBox;
class HelpButton;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QVBoxLayout;
struct ServiceStatus;

// Configuration is exchanged through setValues()/applyTo(). The language
// preference is saved separately when the user changes it.
class SettingsPage : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);

    void setValues(const Config& config);
    void setServiceStatus(const ServiceStatus& status);
    // Fills only the settings fields into an existing config, leaving upstreams,
    // pools and rules untouched.
    void applyTo(Config& config) const;

signals:
    void saveRequested();
    void reloadRequested();
    void installServiceRequested();
    void uninstallServiceRequested();
    void startServiceRequested();
    void stopServiceRequested();
    void enableServiceAutostartRequested();
    void disableServiceAutostartRequested();
    void refreshServiceStatusRequested();
    void openDataFolderRequested();
    void queryLogDisplayChanged(bool enabled);

public slots:
    void setServiceStatus(const QString& text);

private:
    QPushButton* actionButton(const QString& text, void (SettingsPage::*request)());
    void buildGeneralTab(QVBoxLayout* general);
    void buildDnsTab(QVBoxLayout* dns);
    void buildInboundProxy(QVBoxLayout* proxies);
    void buildOutboundProxy(QVBoxLayout* proxies);
    void buildServiceTab(QVBoxLayout* service);

    QComboBox* languageCombo_ = nullptr;
    HelpButton* languageInfo_ = nullptr;
    QCheckBox* forwardProxyCheck_ = nullptr;
    QSpinBox* forwardProxyPort_ = nullptr;
    QLineEdit* forwardProxyUsername_ = nullptr;
    QLineEdit* forwardProxyPassword_ = nullptr;
    QSpinBox* forwardProxyMaxClients_ = nullptr;
    QSpinBox* forwardProxyIdleTimeout_ = nullptr;
    QCheckBox* forwardProxyAllowPlainHttp_ = nullptr;
    HelpButton* forwardProxyInfo_ = nullptr;
    QCheckBox* upstreamProxyCheck_ = nullptr;
    QComboBox* upstreamProxyType_ = nullptr;
    QLineEdit* upstreamProxyAddress_ = nullptr;
    QSpinBox* upstreamProxyPort_ = nullptr;
    QLineEdit* upstreamProxyUsername_ = nullptr;
    QLineEdit* upstreamProxyPassword_ = nullptr;
    HelpButton* upstreamProxyInfo_ = nullptr;
    int upstreamProxySuggestedPort_ = 1080;
    QSpinBox* portSpin_ = nullptr;
    QSpinBox* cacheSpin_ = nullptr;
    QSpinBox* minTtlSpin_ = nullptr;
    QSpinBox* maxTtlSpin_ = nullptr;
    QSpinBox* negativeTtlSpin_ = nullptr;
    QCheckBox* systemDnsCheck_ = nullptr;
    QCheckBox* ipv6Check_ = nullptr;
    QCheckBox* leakPreventCheck_ = nullptr;
    QLineEdit* testHostname_ = nullptr;
    QSpinBox* concurrentChecks_ = nullptr;
    QCheckBox* clearOnChange_ = nullptr;
    QCheckBox* injectedDns_ = nullptr;
    QCheckBox* blockResolverTcp_ = nullptr;
    QCheckBox* portalAndLocal_ = nullptr;
    QCheckBox* dnssecCheck_ = nullptr;
    QCheckBox* autostartCheck_ = nullptr;
    QCheckBox* closeToTrayCheck_ = nullptr;
    QComboBox* logLevelCombo_ = nullptr;
    QLineEdit* logFileEdit_ = nullptr;
    QCheckBox* queryLogCheck_ = nullptr;
    QComboBox* queryLogFilterCombo_ = nullptr;
    QLabel* serviceStatus_ = nullptr;
};
