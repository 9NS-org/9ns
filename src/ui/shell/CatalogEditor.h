#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include "core/config/Config.h"
class ConfigLoadSave;
class ConfigSession;
struct InterfaceInfo;

class CatalogEditor {
public:
    struct Pages {
        std::function<bool(UpstreamConfig& server, const std::string& testHostname)> runUpstreamDialog;
        std::function<bool(PoolConfig& pool, const std::vector<UpstreamConfig>& upstreams)> runPoolDialog;
        std::function<bool(RuleConfig& rule, const std::vector<UpstreamConfig>& upstreams,
                           const std::vector<PoolConfig>& pools, const std::vector<InterfaceInfo>& interfaces)> runRuleDialog;
        std::function<bool(const QString& title, int count)> confirmDelete;
        std::function<void()> clearUpstreamSelection;
        std::function<void()> clearPoolSelection;
        std::function<int()> selectedRuleRow;
        std::function<void(int row)> selectRuleRow;
        std::function<void(const std::vector<UpstreamConfig>& upstreams)> setUpstreams;
        std::function<void(const std::vector<PoolConfig>& pools)> setPools;
        std::function<void(const QList<QPair<QString, QString>>& targets, const std::string& current)> setDefaultTargets;
        std::function<void(const std::vector<RuleConfig>& rules)> setRules;
    };

    struct Ui {
        std::function<bool()> guardWrites;
        std::function<void()> beforeUpstreamRefresh;
    };

    CatalogEditor(ConfigSession& session, ConfigLoadSave& store, Pages pages, Ui ui)
        : session_(session), store_(store), pages_(std::move(pages)), ui_(std::move(ui)) {}

    void addUpstream();
    void editUpstreamById(const QString& id);
    void deleteUpstreams(const QStringList& ids);
    void addPool();
    void editPoolById(const QString& id);
    void deletePools(const QStringList& ids);
    void addRule();
    void editRule();
    void deleteRule();
    void moveRule(int row, int delta);
    void setDefaultTarget(const QString& name);
    void refreshUpstreams();
    void refreshPools();
    void refreshDefaultTargetCombo();
    void refreshRules();
    void populateCatalog();

private:
    Config& draft() { return session_.draft(); }
    const Config& draft() const { return session_.draft(); }

    ConfigSession& session_;
    ConfigLoadSave& store_;
    Pages pages_;
    Ui ui_;
};
