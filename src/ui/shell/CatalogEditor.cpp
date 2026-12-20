#include "ui/shell/CatalogEditor.h"
#include <algorithm>
#include <string>
#include <QCoreApplication>
#include <QString>
#include "core/config/Config.h"
#include "ui/models/ConfigSession.h"
#include "ui/shell/ConfigLoadSave.h"
#include "ui/shell/ServiceControl.h"

namespace {

int indexOfName(const std::vector<UpstreamConfig>& items, const QString& id) {
    const auto it = std::find_if(items.begin(), items.end(),
                                 [&](const UpstreamConfig& u) {
                                     return QString::fromStdString(u.name) == id;
                                 });
    if (it == items.end()) return -1;
    return static_cast<int>(std::distance(items.begin(), it));
}

int indexOfName(const std::vector<PoolConfig>& items, const QString& id) {
    const auto it = std::find_if(items.begin(), items.end(),
                                 [&](const PoolConfig& p) {
                                     return QString::fromStdString(p.name) == id;
                                 });
    if (it == items.end()) return -1;
    return static_cast<int>(std::distance(items.begin(), it));
}

}  // namespace

void CatalogEditor::addUpstream() {
    if (!ui_.guardWrites()) return;
    UpstreamConfig server;
    if (!pages_.runUpstreamDialog(server, session_.saved().testHostname)) return;
    if (store_.commitNewUpstream(server)) {
        refreshUpstreams();
        refreshDefaultTargetCombo();
    }
}

void CatalogEditor::editUpstreamById(const QString& id) {
    if (!ui_.guardWrites()) return;
    const int row = indexOfName(draft().upstreams, id);
    if (row < 0) {
        refreshUpstreams();
        return;
    }
    UpstreamConfig server = draft().upstreams[static_cast<size_t>(row)];
    if (pages_.runUpstreamDialog(server, session_.saved().testHostname)) {
        store_.commitEditedUpstream(server, row);
        refreshUpstreams();
        refreshDefaultTargetCombo();
        refreshPools();
        refreshRules();
    }
}

void CatalogEditor::deleteUpstreams(const QStringList& ids) {
    if (!ui_.guardWrites()) return;
    if (ids.isEmpty()) return;
    if (!pages_.confirmDelete(QCoreApplication::translate("MainWindow", "Delete Servers"), ids.size())) return;
    store_.deleteUpstreams(ids);
    refreshUpstreams();
    refreshDefaultTargetCombo();
    refreshPools();
    refreshRules();
    pages_.clearUpstreamSelection();
}

void CatalogEditor::addPool() {
    if (!ui_.guardWrites()) return;
    PoolConfig pool;
    if (!pages_.runPoolDialog(pool, draft().upstreams)) return;
    session_.mutateDraft([&pool](Config& c) { c.pools.push_back(pool); });
    refreshPools();
    refreshDefaultTargetCombo();
}

void CatalogEditor::editPoolById(const QString& id) {
    if (!ui_.guardWrites()) return;
    const int row = indexOfName(draft().pools, id);
    if (row < 0) {
        refreshPools();
        return;
    }
    PoolConfig pool = draft().pools[static_cast<size_t>(row)];
    if (pages_.runPoolDialog(pool, draft().upstreams)) {
        store_.commitEditedPool(pool, row);
        refreshPools();
        refreshDefaultTargetCombo();
        refreshRules();
    }
}

void CatalogEditor::deletePools(const QStringList& ids) {
    if (!ui_.guardWrites()) return;
    if (ids.isEmpty()) return;
    if (!pages_.confirmDelete(QCoreApplication::translate("MainWindow", "Delete Pools"), ids.size())) return;
    store_.deletePools(ids);
    refreshPools();
    refreshDefaultTargetCombo();
    refreshRules();
    pages_.clearPoolSelection();
}

void CatalogEditor::addRule() {
    if (!ui_.guardWrites()) return;
    RuleConfig rule;
    if (!pages_.runRuleDialog(rule, draft().upstreams, draft().pools,
                              ServiceControl::listNetworkInterfaces())) return;
    session_.addRule(rule);
    refreshRules();
}

void CatalogEditor::editRule() {
    if (!ui_.guardWrites()) return;
    int row = pages_.selectedRuleRow();
    if (row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    RuleConfig rule = draft().rules[static_cast<size_t>(row)];
    if (!pages_.runRuleDialog(rule, draft().upstreams, draft().pools,
                              ServiceControl::listNetworkInterfaces())) return;
    session_.mutateDraft([&rule, row](Config& c) { c.rules[static_cast<size_t>(row)] = rule; });
    refreshRules();
}

void CatalogEditor::deleteRule() {
    if (!ui_.guardWrites()) return;
    int row = pages_.selectedRuleRow();
    if (row < 0 || row >= static_cast<int>(draft().rules.size())) return;
    if (draft().rules[row].isDefaultRule) return;
    session_.mutateDraft([row](Config& c) { c.rules.erase(c.rules.begin() + row); });
    refreshRules();
}

void CatalogEditor::moveRule(int row, int delta) {
    if (!ui_.guardWrites()) return;
    const int count = static_cast<int>(draft().rules.size());
    if (row < 0 || row >= count || draft().rules[row].isDefaultRule) return;
    const int target = row + delta;
    if (target < 0 || target >= count || draft().rules[target].isDefaultRule) return;
    session_.mutateDraft([row, target](Config& c) { std::swap(c.rules[row], c.rules[target]); });
    refreshRules();
    pages_.selectRuleRow(target);
}

void CatalogEditor::setDefaultTarget(const QString& name) {
    session_.mutateDraft([&name](Config& c) {
        c.defaultTarget = name.toStdString();
        c.defaultUpstream = c.defaultTarget;
    });
}

void CatalogEditor::refreshUpstreams() {
    if (ui_.beforeUpstreamRefresh) ui_.beforeUpstreamRefresh();
    pages_.setUpstreams(draft().upstreams);
}

void CatalogEditor::refreshPools() {
    pages_.setPools(draft().pools);
}

void CatalogEditor::refreshDefaultTargetCombo() {
    QList<QPair<QString, QString>> targets;
    for (const auto& p : draft().pools) {
        targets.append({QCoreApplication::translate("MainWindow", "[Pool] %1").arg(QString::fromStdString(p.name)),
                        QString::fromStdString(p.name)});
    }
    for (const auto& u : draft().upstreams) {
        targets.append({QCoreApplication::translate("MainWindow", "[Server] %1").arg(QString::fromStdString(u.name)),
                        QString::fromStdString(u.name)});
    }
    const std::string cur = !draft().defaultTarget.empty() ? draft().defaultTarget : draft().defaultUpstream;
    pages_.setDefaultTargets(targets, cur);
}

void CatalogEditor::refreshRules() {
    pages_.setRules(draft().rules);
}

void CatalogEditor::populateCatalog() {
    refreshUpstreams();
    refreshPools();
    refreshDefaultTargetCombo();
    refreshRules();
}
