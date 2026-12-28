#pragma once

#include <QSet>
#include <QWidget>
#include <functional>
#include <string>
#include <vector>
#include "core/config/Config.h"

class QComboBox;
class QLabel;
class QPushButton;
class QTabWidget;
class DnsCheckerPage;
class RulesPage;
class SelectableTable;
class ServersPoolsPage : public QWidget {
    Q_OBJECT

public:
    enum class UpstreamStatusStyle {
        Neutral,
        Success,
        Failure,
    };

    explicit ServersPoolsPage(QWidget* parent = nullptr);

    void setUpstreams(const std::vector<UpstreamConfig>& upstreams);
    void setPools(const std::vector<PoolConfig>& pools);
    // Options must be provided as display label + stable name pairs.
    void setDefaultTargets(const QList<QPair<QString, QString>>& targets, const std::string& current);
    std::string defaultTarget() const;

    QStringList selectedUpstreamIds() const;
    QStringList selectedPoolIds() const;
    void selectUpstream(const QString& id);
    void clearUpstreamSelection();
    void clearPoolSelection();
    void setUpstreamStatus(const QString& id, const QString& text, bool isFailure);
    void setUpstreamStatus(const QString& id, const QString& text, UpstreamStatusStyle style);
    void setUpstreamActionMessage(const QString& message, bool error = true);
    bool personalAvailable() const { return personalPage_ != nullptr; }
    void showPersonalTab();
    void showDnsServersTab();
    void showPoolsTab();
    void showRulesTab();
    void showDnsCheckerTab();
    int currentTab() const;
    RulesPage* rulesPage() const;
    DnsCheckerPage* dnsCheckerPage() const { return dnsCheckerPage_; }

    bool runUpstreamDialog(UpstreamConfig& server, const std::string& testHostname);
    bool runPoolDialog(PoolConfig& pool, const std::vector<UpstreamConfig>& upstreams);
    bool runPublicResolversDialog(Config& draft, const Config& saved,
                                  const std::function<void()>& onModified);
    bool confirmDelete(const QString& title, int count);
    void showInfoBox(const QString& title, const QString& message);
signals:
    void addPersonalRequested(QString name, quint16 port);
    void addUpstreamRequested();
    void editUpstreamRequested(const QString& id);
    void deleteUpstreamsRequested(const QStringList& ids);
    void testUpstreamsRequested(const QStringList& ids);
    void addPoolRequested();
    void editPoolRequested(const QString& id);
    void deletePoolsRequested(const QStringList& ids);
    void defaultTargetChanged(const QString& name);
    void openPublicResolversRequested();

private:
    void updateActionState();
    void applyPoolStatuses();

    QTabWidget* tabs_ = nullptr;
    SelectableTable* upstreamTable_ = nullptr;
    SelectableTable* poolTable_ = nullptr;
    RulesPage* rulesPage_ = nullptr;
    QWidget* personalPage_ = nullptr;
    DnsCheckerPage* dnsCheckerPage_ = nullptr;
    QLabel* upstreamActionMessage_ = nullptr;
    QSet<QString> failedUpstreams_;
    std::vector<PoolConfig> pools_;
    QComboBox* defaultTargetCombo_ = nullptr;
    QLabel* upstreamSelectionLabel_ = nullptr;
    QLabel* poolSelectionLabel_ = nullptr;
    QPushButton* editUpstreamButton_ = nullptr;
    QPushButton* deleteUpstreamButton_ = nullptr;
    QPushButton* testUpstreamButton_ = nullptr;
    QPushButton* clearUpstreamButton_ = nullptr;
    QPushButton* editPoolButton_ = nullptr;
    QPushButton* deletePoolButton_ = nullptr;
    QPushButton* clearPoolButton_ = nullptr;
};
