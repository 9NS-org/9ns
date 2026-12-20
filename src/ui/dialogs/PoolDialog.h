#pragma once
#include <algorithm>
#include <string>
#include <vector>
#include "core/config/Config.h"
inline std::vector<std::string> poolMemberListOrder(const std::vector<std::string>& poolServers,
                                                    const std::vector<std::string>& upstreamNames) {
    std::vector<std::string> order = poolServers;
    for (const std::string& name : upstreamNames) {
        if (std::find(order.begin(), order.end(), name) == order.end()) {
            order.push_back(name);
        }
    }
    return order;
}
#if __has_include(<QDialog>)

#include <QDialog>
#include <QString>

class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class PoolDialog : public QDialog {
    Q_OBJECT

public:
    explicit PoolDialog(PoolConfig& pool, const std::vector<UpstreamConfig>& availableUpstreams, QWidget* parent = nullptr);
    ~PoolDialog() override = default;

private slots:
    void onSaveClicked();
    void onMoveUp();
    void onMoveDown();
    void filterServers(const QString& query);
    void selectAllServers();
    void clearServerSelection();
    void updateSelectionSummary();
    void togglePoolMember(QListWidgetItem* item);

private:
    void buildUi();
    void updateMoveButtonState();
    bool isPoolItemSelected(QListWidgetItem* item) const;
    void setPoolItemSelected(QListWidgetItem* item, bool selected);
    void refreshPoolItemDisplay(QListWidgetItem* item);
    bool eventFilter(QObject* watched, QEvent* event) override;

    PoolConfig& pool_;
    const std::vector<UpstreamConfig>& upstreams_;

    QLineEdit* nameEdit_ = nullptr;
    QComboBox* strategyCombo_ = nullptr;
    QLineEdit* serverSearch_ = nullptr;
    QListWidget* serverList_ = nullptr;
    QLabel* selectionSummary_ = nullptr;
    QPushButton* moveUpBtn_ = nullptr;
    QPushButton* moveDownBtn_ = nullptr;
};

#endif
