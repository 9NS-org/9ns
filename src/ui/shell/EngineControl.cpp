#include "ui/shell/EngineControl.h"
#include <exception>
#include <QCoreApplication>
#include <QString>
#include "core/config/CacheClear.h"
#include "core/config/Config.h"
#include "core/resolver/Engine.h"
#include "core/shared/Logger.h"
#include "ui/models/ConfigSession.h"
#include "ui/shell/ServiceControl.h"

bool EngineControl::running() const {
    return engine_.running();
}

void EngineControl::toggleEngine() {
    if (engine_.running()) {
        engine_.stop();
        ui_.updateState();
        return;
    }
    if (ui_.serviceRunning && ui_.serviceRunning()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Stop the background service before starting the desktop DNS engine. Both cannot run simultaneously as they use the same DNS listener port."));
        return;
    }
    if (!ui_.guardWrites()) return;
    Config candidate = ui_.collectSettings();
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        ui_.error(QCoreApplication::translate("MainWindow", "Cannot start engine: %1").arg(QString::fromUtf8(e.what())));
        return;
    }
    QString error;
    session_.setDraft(candidate);
    if (!session_.save(error)) {
        ui_.error(QCoreApplication::translate("MainWindow", "Cannot start engine: the configuration was not saved (%1)").arg(error));
        return;
    }
    try {
        engine_.start(candidate, [this](const ResolveEvent& ev) { ui_.dispatchEvent(ev); });
        applyRuntimeConfig(candidate);
    } catch (const std::exception& e) {
        ui_.error(QCoreApplication::translate("MainWindow", "Cannot start engine: %1").arg(QString::fromUtf8(e.what())));
    }
    ui_.updateState();
}

void EngineControl::flushCache() {
    if (engine_.resolver()) {
        engine_.resolver()->cache().flush();
        logger_.log(Logger::Level::Info, "DNS cache flushed by user");
        ui_.status(QCoreApplication::translate("MainWindow", "The reply cache has been cleared."));
    }
}

void EngineControl::clearDnsCacheAfterChange() {
    const bool ok = clearAfterChange([this] {
        if (auto* resolver = engine_.resolver()) resolver->cache().flush();
    }, [] { return ServiceControl::flushSystemDnsCache(); });
    if (!ok) logger_.log(Logger::Level::Error, "Windows DNS cache flush failed after configuration change");
}

StatusPresenter::ViewState EngineControl::collectViewState() {
    StatusPresenter::ViewState s;
    s.running = engine_.running();
    s.port = engine_.port();
    s.systemDnsActive = engine_.systemDnsActive();
    s.systemDnsConfigured = runtimeConfig_.systemDns;
    s.forwardProxyEnabled = engine_.forwardProxyEnabled();
    s.forwardProxyRunning = engine_.forwardProxyRunning();
    s.forwardProxyPort = engine_.forwardProxyPort();
    s.savedProxyEnabled = session_.saved().forwardProxy.enabled;
    if (auto* resolver = engine_.resolver()) {
        s.cacheHits = resolver->cache().hits();
        s.cacheMisses = resolver->cache().misses();
    }
    return s;
}
