#pragma once
#include <filesystem>
#include <functional>
#include <utility>
#include <QString>
#include "core/config/Config.h"
#include "ui/models/ConfigSession.h"
class ConfigSession;
class Logger;
class QWidget;
class ConfigLoadSave {
public:
    struct Ui {
        std::function<void(const QString& message)> error;
        std::function<void(const QString& message)> status;
        std::function<void(const QString& title, const QString& message)> info;
        std::function<void(const QString& message)> upstreamError;
        std::function<void()> rebuildBanner;
        std::function<void()> populate;
        std::function<void()> updateState;
        std::function<void()> refreshRules;
        std::function<int()> selectedRuleRow;
    };

    ConfigLoadSave(ConfigSession& session, Logger& logger, std::filesystem::path configPath,
                   std::function<Config()> collectSettings, Ui ui, QWidget* parent)
        : session_(session), logger_(logger), configPath_(std::move(configPath)),
          collectSettings_(std::move(collectSettings)), ui_(std::move(ui)), parent_(parent) {}

    void loadConfigFile();
    bool guardWrites();
    bool guardUpstreamWrites();
    bool confirmDiscardDraft(const QString& reason);
    bool confirmReplacement(const QString& reason);
    bool commitEditedUpstream(const UpstreamConfig& server, int row);
    bool commitEditedPool(const PoolConfig& pool, int row);
    bool commitNewUpstream(const UpstreamConfig& server);
    void deleteUpstreams(const QStringList& ids);
    void deletePools(const QStringList& ids);
    void addDomainToRule(const QString& domain, int preferredRow = -1);
    void blockDomain(const QString& domain);
    void bypassDomain(const QString& domain);
    void onSaveConfig();
    void onReloadConfig();
    void onImportConfig();
    void onExportConfig();
    void onOpenLogFolder();
    bool openLog();
    const QString& logError() const { return logError_; }

private:
    Config& draft() { return session_.draft(); }
    const Config& draft() const { return session_.draft(); }

    ConfigSession& session_;
    Logger& logger_;
    std::filesystem::path configPath_;
    std::function<Config()> collectSettings_;
    Ui ui_;
    QWidget* parent_;
    QString logError_;
};
