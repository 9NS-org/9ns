#pragma once
#include <functional>
#include <utility>
#include "core/config/Config.h"
#include "ui/shell/StatusPresenter.h"
class ConfigSession;
class Engine;
class Logger;
struct ResolveEvent;
class EngineControl {
public:
    struct Ui {
        std::function<void(const QString& message)> error;
        std::function<void(const QString& message)> status;
        std::function<void()> updateState;
        std::function<Config()> collectSettings;
        std::function<bool()> guardWrites;
        std::function<bool()> serviceRunning;
        std::function<void(const ResolveEvent& ev)> dispatchEvent;
    };

    EngineControl(Engine& engine, Logger& logger, ConfigSession& session, Ui ui)
        : engine_(engine), logger_(logger), session_(session), ui_(std::move(ui)) {}
    void toggleEngine();
    void flushCache();
    void clearDnsCacheAfterChange();
    void applyRuntimeConfig(const Config& config) { runtimeConfig_ = config; }
    bool running() const;
    StatusPresenter::ViewState collectViewState();

private:
    Engine& engine_;
    Logger& logger_;
    ConfigSession& session_;
    Ui ui_;
    Config runtimeConfig_;
};
