#pragma once
#include <QWidget>
#include <string>
#include <vector>
#include "core/config/Config.h"

class QPushButton;
class QTableWidget;
struct InterfaceInfo;


class RulesPage : public QWidget {
    Q_OBJECT

public:
    explicit RulesPage(QWidget* parent = nullptr);

    void setRules(const std::vector<RuleConfig>& rules);
    int selectedRow() const;
    void selectRow(int row);

    bool runRuleDialog(RuleConfig& rule, const std::vector<UpstreamConfig>& upstreams,
                       const std::vector<PoolConfig>& pools,
                       const std::vector<InterfaceInfo>& interfaces);

signals:
    void addRequested();
    void editRequested(int row);
    void deleteRequested(int row);
    void moveRequested(int row, int delta);

private:
    QTableWidget* ruleTable_ = nullptr;
    QPushButton* editButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QPushButton* upButton_ = nullptr;
    QPushButton* downButton_ = nullptr;

    void updateActionState();
};
