#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
#include <functional>
#include <QDialog>
#include <QString>
#include "core/config/Config.h"
#include "ui/models/ResolverJobs.h"
#include "ui/widgets/LatencyTable.h"
#include "web/PublicResolverCatalog.h"
#include "web/PublicResolversLoader.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableWidget;
class PublicResolversDialog : public QDialog {
    Q_OBJECT

public:
    struct Services {
        std::function<std::vector<PublicDnsItem>(bool, std::string&)> load;
        ResolverJobs::Probe probe;
        std::function<void(const QString&, const QString&, bool warning)> notice;
        std::function<bool(QString&)> poolName;
        std::function<bool(const std::vector<PublicDnsItem>&, const std::optional<std::string>&,
                           std::string&, size_t&)>
            commitSelection;
    };

    PublicResolversDialog(Config& config, const Config& preferences, QWidget* parent = nullptr);
    PublicResolversDialog(Config& config, Services services, QWidget* parent = nullptr);
    ~PublicResolversDialog() override;
    void done(int result) override;

signals:
    void configurationModified();

private slots:
    void onFilterChanged();
    void onRefreshFromWeb();
    void onImportFromFile();
    void onPingSelected();
    void onAddSelectedToServers();
    void onCreatePoolFromSelected();
    void onCopyStamp();
    void onSelectionChanged();
    void onPingFinished(const PingResult& result);

private:
    void buildUi();
    void loadData(bool forceRefresh);
    void onLoadFinished(bool empty, const std::string& error);
    bool commitSelection(const std::vector<PublicDnsItem>& selection,
                         const std::optional<std::string>& poolName,
                         std::string& error, size_t& count);
    void populateTable();
    std::vector<int> selectedItemIndices() const;
    int rowForItem(int itemIndex) const;
    Config& config_;
    Services services_;
    PublicResolverCatalog catalog_;
    ResolverJobs* jobs_ = nullptr;
    quint64 pingGeneration_ = 0;
    int progressTotal_ = 0;
    int progressDone_ = 0;
    QLineEdit* searchEdit_ = nullptr;
    QComboBox* protocolCombo_ = nullptr;
    QCheckBox* dnssecCheck_ = nullptr;
    QCheckBox* noLogCheck_ = nullptr;
    QCheckBox* noFilterCheck_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QPushButton* refreshBtn_ = nullptr;
    QPushButton* pingBtn_ = nullptr;
    QPushButton* addServersBtn_ = nullptr;
    QPushButton* createPoolBtn_ = nullptr;
    QPushButton* copyStampBtn_ = nullptr;
};
