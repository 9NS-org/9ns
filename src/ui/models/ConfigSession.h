#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <system_error>

#include <QFile>
#include <QObject>
#include <QString>

#include "core/config/Config.h"
inline std::filesystem::path configFilePath(const QString& name) {
    return QFile(name).filesystemFileName();
}
inline QString configFileName(const std::filesystem::path& path) {
    return QFile(path).fileName();
}
class ConfigSession : public QObject {
    Q_OBJECT

public:
    enum class State { Missing, Loaded, Failed };
    using ExistsProbe = std::function<bool(const std::filesystem::path&, std::error_code&)>;
    explicit ConfigSession(std::filesystem::path configPath, QObject* parent = nullptr,
                           ExistsProbe existsProbe = {});
    ~ConfigSession() override = default;

    ConfigSession(const ConfigSession&) = delete;
    ConfigSession& operator=(const ConfigSession&) = delete;

    State state() const { return state_; }
    QString loadError() const { return loadError_; }
    Config& draft() { return draft_; }
    const Config& draft() const { return draft_; }
    void setDraft(Config config);
    void mutateDraft(const std::function<void(Config&)>& mutate);
    void markDirty();
    const Config& saved() const { return saved_; }
    bool isDirty() const { return dirty_; }
    bool writesBlocked() const { return state_ == State::Failed; }
    bool save(QString& error);
    bool needsWizard() const { return !writesBlocked() && !saved_.firstStartWizard; }
    bool finishWizard(Config candidate, QString& error);
    void addRule(const RuleConfig& rule);
    bool reload(QString& error);
    bool replaceFromFile(const std::filesystem::path& source, QString& error);

signals:
    void changed();

    void dnsCacheClearRequested();
private:
    void setState(State state, QString loadError);
    bool persist(const Config& candidate, QString& error);
    void acceptSaved(const Config& candidate);

    std::filesystem::path configPath_;
    ExistsProbe existsProbe_;
    State state_ = State::Missing;
    QString loadError_;
    Config draft_;
    Config saved_;
    bool dirty_ = false;
    bool initialLoad_ = true;
};
