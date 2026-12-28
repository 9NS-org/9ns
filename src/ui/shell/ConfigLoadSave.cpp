#include "ui/shell/ConfigLoadSave.h"
#include <algorithm>
#include <exception>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QMessageBox>
#include <QStringList>
#include <QUrl>
#include "core/config/Config.h"
#include "core/shared/Logger.h"
#include "core/shared/Text.h"
#include "ui/models/ConfigSession.h"
#include "ui/models/DeletionPlan.h"
#include "ui/shell/ServiceControl.h"

namespace {

std::filesystem::path resolveLogPath(const std::filesystem::path& dataDir, const std::string& name) {
    if (name.empty()) {
        return {};
    }
    const std::filesystem::path relative = std::filesystem::path(name).lexically_normal();
    if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()) {
        throw std::runtime_error("log_file must be a file name inside the data folder");
    }
    for (const auto& part : relative) {
        if (part == "..") {
            throw std::runtime_error("log_file must not leave the data folder");
        }
    }
    return (dataDir / relative).lexically_normal();
}

}  // namespace

void ConfigLoadSave::loadConfigFile() {
    QString error;
    const bool ok = session_.reload(error);
    if (!ok) {
        ui_.rebuildBanner();
        ui_.error(QCoreApplication::translate("MainWindow", "Error loading config: ") + error);
        return;
    }
    ui_.rebuildBanner();
}

bool ConfigLoadSave::guardWrites() {
    if (session_.writesBlocked()) {
        ui_.error(QCoreApplication::translate("MainWindow", "The configuration file could not be loaded (%1), so changes are disabled.\n"
                     "Repair the file in the data folder or import a replacement configuration.")
                      .arg(session_.loadError()));
        return false;
    }
    return true;
}

bool ConfigLoadSave::guardUpstreamWrites() {
    if (session_.writesBlocked()) {
        const QString message = QCoreApplication::translate("MainWindow",
            "The configuration file could not be loaded (%1), so changes are disabled.\n"
            "Repair the file in the data folder or import a replacement configuration.")
                                  .arg(session_.loadError());
        if (ui_.upstreamError) {
            ui_.upstreamError(message);
        } else {
            ui_.error(message);
        }
        return false;
    }
    return true;
}

namespace {
void reportUpstreamError(const ConfigLoadSave::Ui& ui, const QString& message) {
    if (ui.upstreamError) {
        ui.upstreamError(message);
    } else {
        ui.error(message);
    }
}
}

bool ConfigLoadSave::confirmDiscardDraft(const QString& reason) {
    if (!session_.isDirty()) {
        return true;
    }
    const QMessageBox::StandardButton choice = QMessageBox::question(
        parent_, QCoreApplication::translate("MainWindow", "Unsaved Changes"),
        QCoreApplication::translate("MainWindow", "%1\n\nYou have unsaved configuration changes. Save them before continuing?").arg(reason),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (choice == QMessageBox::Cancel) {
        return false;
    }
    if (choice == QMessageBox::Save) {
        QString error;
        if (!session_.save(error)) {
            ui_.error(QCoreApplication::translate("MainWindow", "Could not save the configuration: %1").arg(error));
            return false;
        }
    }
    return true;
}
bool ConfigLoadSave::confirmReplacement(const QString& reason) {
    return QMessageBox::question(parent_, QCoreApplication::translate("MainWindow", "Replace Configuration"),
                                 QCoreApplication::translate("MainWindow", "%1\n\nReplace the current configuration?").arg(reason),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}
bool ConfigLoadSave::commitEditedUpstream(const UpstreamConfig& server, int row) {
    if (!guardUpstreamWrites()) return false;
    if (server.name.empty()) {
        reportUpstreamError(ui_, QCoreApplication::translate("MainWindow", "Every upstream needs a name."));
        return false;
    }
    const std::string oldName = draft().upstreams[static_cast<size_t>(row)].name;
    const bool renamed = (oldName != server.name);
    if (renamed) {
        for (const auto& other : draft().upstreams) {
            if (other.name == server.name) {
                reportUpstreamError(ui_, QCoreApplication::translate("MainWindow", "An upstream named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return false;
            }
        }
        for (const auto& pool : draft().pools) {
            if (pool.name == server.name) {
                reportUpstreamError(ui_, QCoreApplication::translate("MainWindow", "A pool named '%1' already exists.").arg(QString::fromStdString(server.name)));
                return false;
            }
        }
    }
    Config candidate = draft();
    candidate.upstreams[static_cast<size_t>(row)] = server;
    if (renamed) {
        renameTargetReferences(candidate, oldName, server.name);
    }
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        reportUpstreamError(ui_, QCoreApplication::translate("MainWindow", "The edited server is not usable: %1").arg(QString::fromUtf8(e.what())));
        return false;
    }

    session_.setDraft(std::move(candidate));
    return true;
}

bool ConfigLoadSave::commitEditedPool(const PoolConfig& pool, int row) {
    if (pool.name.empty()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Every pool needs a name."));
        return false;
    }
    const std::string oldName = draft().pools[static_cast<size_t>(row)].name;
    const bool renamed = (oldName != pool.name);
    if (renamed) {
        for (const auto& other : draft().pools) {
            if (other.name == pool.name) {
                ui_.error(QCoreApplication::translate("MainWindow", "A pool named '%1' already exists.").arg(QString::fromStdString(pool.name)));
                return false;
            }
        }
        for (const auto& upstream : draft().upstreams) {
            if (upstream.name == pool.name) {
                ui_.error(QCoreApplication::translate("MainWindow", "An upstream named '%1' already exists.").arg(QString::fromStdString(pool.name)));
                return false;
            }
        }
    }

    Config candidate = draft();
    candidate.pools[static_cast<size_t>(row)] = pool;
    if (renamed) {
        renameTargetReferences(candidate, oldName, pool.name);
    }
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        ui_.error(QCoreApplication::translate("MainWindow", "The edited pool is not usable: %1").arg(QString::fromUtf8(e.what())));
        return false;
    }

    session_.setDraft(std::move(candidate));
    return true;
}
void ConfigLoadSave::onSaveConfig() {
    if (!guardWrites()) return;
    session_.setDraft(collectSettings_());
    QString error;
    if (!session_.save(error)) {
        ui_.error(QCoreApplication::translate("MainWindow", "Error saving settings: %1").arg(error));
        return;
    }
    QStringList sideEffects;
    QString sideEffectError;
    if (!ServiceControl::setAutostartRegistry(session_.draft().autostart, sideEffectError)) {
        sideEffects << QCoreApplication::translate("MainWindow", "autostart: %1").arg(sideEffectError);
    }
    if (!openLog()) {
        sideEffects << QCoreApplication::translate("MainWindow", "log file: %1").arg(logError_);
    }
    if (sideEffects.isEmpty()) {
        ui_.status(QCoreApplication::translate("MainWindow", "Settings saved successfully."));
    } else {
        // A side-effect failure is actionable, so it stays a deliberate dialog.
        QMessageBox::warning(parent_, QCoreApplication::translate("MainWindow", "Saved with problems"),
                             QCoreApplication::translate("MainWindow", "The configuration was saved, but some actions failed:\n%1")
                                 .arg(sideEffects.join(QStringLiteral("\n"))));
    }
}

void ConfigLoadSave::onReloadConfig() {
    if (!confirmDiscardDraft(QCoreApplication::translate("MainWindow", "Reloading discards your unsaved changes."))) {
        return;
    }
    QString error;
    if (!session_.reload(error)) {
        ui_.rebuildBanner();
        ui_.error(QCoreApplication::translate("MainWindow", "Could not reload the configuration: %1").arg(error));
        return;
    }
    ui_.rebuildBanner();
    ui_.populate();
    ui_.updateState();
}
bool ConfigLoadSave::openLog() {
    try {
        const std::filesystem::path path = resolveLogPath(configPath_.parent_path(), draft().logFile);
        Logger::Level level = Logger::Level::Info;
        if (draft().logLevel == "error") level = Logger::Level::Error;
        if (draft().logLevel == "debug") level = Logger::Level::Debug;
        logger_.open(path, level);
        return true;
    } catch (const std::exception& e) {
        logError_ = QString::fromUtf8(e.what());
        return false;
    }
}
void ConfigLoadSave::onImportConfig() {
    if (!confirmReplacement(QCoreApplication::translate("MainWindow", "Importing a configuration replaces your current one."))) {
        return;
    }
    if (!confirmDiscardDraft(QCoreApplication::translate("MainWindow", "Importing a configuration replaces your current one."))) {
        return;
    }
    QString file = QFileDialog::getOpenFileName(parent_, QCoreApplication::translate("MainWindow", "Import Configuration"),
                                                configFileName(configPath_.parent_path()),
                                                QCoreApplication::translate("MainWindow", "JSON Configuration (*.json)"));
    if (file.isEmpty()) return;
    QString error;
    if (!session_.replaceFromFile(configFilePath(file), error)) {
        ui_.rebuildBanner();
        ui_.error(QCoreApplication::translate("MainWindow", "Failed to import configuration: %1").arg(error));
        return;
    }
    ui_.rebuildBanner();
    ui_.populate();
    ui_.updateState();
    QMessageBox::information(parent_, QCoreApplication::translate("MainWindow", "Configuration Imported"), QCoreApplication::translate("MainWindow", "Configuration successfully loaded."));
}

void ConfigLoadSave::onExportConfig() {
    QString file = QFileDialog::getSaveFileName(parent_, QCoreApplication::translate("MainWindow", "Export Configuration"),
                                                configFileName(configPath_.parent_path() / "config.backup.json"),
                                                QCoreApplication::translate("MainWindow", "JSON Configuration (*.json)"));
    if (file.isEmpty()) return;

    try {
        saveConfig(configFilePath(file), collectSettings_());
        ui_.info(QCoreApplication::translate("MainWindow", "Configuration Exported"), QCoreApplication::translate("MainWindow", "Configuration saved to:\n%1").arg(file));
    } catch (const std::exception& e) {
        ui_.error(QCoreApplication::translate("MainWindow", "Failed to export configuration: ") + QString::fromStdString(e.what()));
    }
}

void ConfigLoadSave::onOpenLogFolder() {
    const std::filesystem::path folder = configPath_.parent_path();
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", folder.wstring().c_str(), nullptr, nullptr, SW_SHOW);
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(configFileName(folder)));
#endif
}
bool ConfigLoadSave::commitNewUpstream(const UpstreamConfig& server) {
    if (server.name.empty()) {
        ui_.error(QCoreApplication::translate("MainWindow", "Every upstream needs a name."));
        return false;
    }
    for (const auto& other : draft().upstreams) {
        if (other.name == server.name) {
            ui_.error(QCoreApplication::translate("MainWindow", "An upstream named '%1' already exists.")
                          .arg(QString::fromStdString(server.name)));
            return false;
        }
    }
    for (const auto& pool : draft().pools) {
        if (pool.name == server.name) {
            ui_.error(QCoreApplication::translate("MainWindow", "A pool named '%1' already exists.")
                          .arg(QString::fromStdString(server.name)));
            return false;
        }
    }
    Config candidate = draft();
    candidate.upstreams.push_back(server);
    try {
        validateConfig(candidate);
    } catch (const std::exception& e) {
        ui_.error(QCoreApplication::translate("MainWindow", "The new server is not usable: %1")
                      .arg(QString::fromUtf8(e.what())));
        return false;
    }
    session_.setDraft(std::move(candidate));
    return true;
}

void ConfigLoadSave::deleteUpstreams(const QStringList& ids) {
    if (!guardUpstreamWrites()) return;
    const auto plan = planUpstreamDeletion(draft(), ids);
    QStringList deleted, skipped;
    for (const auto& candidate : plan) {
        if (!candidate.dependents.isEmpty()) {
            skipped << QCoreApplication::translate("MainWindow", "%1 (used by %2)")
                           .arg(candidate.id, candidate.dependents.join(QStringLiteral(", ")));
            continue;
        }
        if (draft().upstreams.size() <= 1) {
            skipped << QCoreApplication::translate("MainWindow", "%1 (used by %2)")
                           .arg(candidate.id, QCoreApplication::translate("MainWindow", "the last upstream cannot be removed"));
            continue;
        }
        const std::string name = candidate.id.toStdString();
        session_.mutateDraft([&name](Config& c) {
            std::erase_if(c.upstreams, [&](const UpstreamConfig& u) { return u.name == name; });
        });
        deleted << candidate.id;
    }
    if (!skipped.isEmpty()) {
        const QString summary = QCoreApplication::translate("MainWindow", "Deleted %1 of %2. Skipped: %3")
                                    .arg(deleted.size())
                                    .arg(ids.size())
                                    .arg(skipped.join(QStringLiteral("; ")));
        reportUpstreamError(ui_, summary);
    } else if (deleted.isEmpty()) {
        reportUpstreamError(ui_, QCoreApplication::translate("MainWindow", "No server was deleted."));
    }
    // Successful deletions only refresh the dependent views; no notification.
}

void ConfigLoadSave::deletePools(const QStringList& ids) {
    const auto plan = planPoolDeletion(draft(), ids);
    QStringList deleted, skipped;
    for (const auto& candidate : plan) {
        if (!candidate.dependents.isEmpty()) {
            skipped << QCoreApplication::translate("MainWindow", "%1 (used by %2)")
                           .arg(candidate.id, candidate.dependents.join(QStringLiteral(", ")));
            continue;
        }
        const std::string name = candidate.id.toStdString();
        session_.mutateDraft([&name](Config& c) {
            std::erase_if(c.pools, [&](const PoolConfig& p) { return p.name == name; });
        });
        deleted << candidate.id;
    }
    const QString summary = QCoreApplication::translate("MainWindow", "Deleted %1 of %2. Skipped: %3")
                                .arg(deleted.size())
                                .arg(ids.size())
                                .arg(skipped.isEmpty() ? QCoreApplication::translate("MainWindow", "none")
                                                       : skipped.join(QStringLiteral("; ")));
    if (deleted.isEmpty()) {
        ui_.error(summary);
    } else {
        ui_.status(summary);
    }
}

void ConfigLoadSave::addDomainToRule(const QString& domain, int preferredRow) {
    if (!guardWrites()) return;
    const QString clean = domain.trimmed();
    if (clean.isEmpty()) return;

    const auto isOrdinary = [this](int row) {
        return row >= 0 && row < static_cast<int>(draft().rules.size()) &&
               !draft().rules[static_cast<size_t>(row)].isDefaultRule;
    };
    int row = isOrdinary(preferredRow) ? preferredRow : -1;
    if (row < 0 && ui_.selectedRuleRow) {
        const int selected = ui_.selectedRuleRow();
        if (isOrdinary(selected)) row = selected;
    }
    if (row < 0) {
        for (int i = 0; i < static_cast<int>(draft().rules.size()); ++i) {
            if (isOrdinary(i)) {
                row = i;
                break;
            }
        }
    }
    if (row < 0) {
        ui_.error(QCoreApplication::translate("MainWindow",
            "No saved rule is available. Create a rule first, then add the domain to it."));
        return;
    }

    const std::string exact = clean.toStdString();
    const std::string wildcard = "*." + exact;
    QString ruleName;
    session_.mutateDraft([&](Config& c) {
        RuleConfig& rule = c.rules[static_cast<size_t>(row)];
        auto addHost = [&rule](const std::string& host) {
            if (std::find(rule.hostnames.begin(), rule.hostnames.end(), host) == rule.hostnames.end()) {
                rule.hostnames.push_back(host);
            }
        };
        addHost(wildcard);
        addHost(exact);
        if (rule.pattern.empty()) rule.pattern = wildcard;
        ruleName = QString::fromStdString(rule.name.empty() ? rule.pattern : rule.name);
    });
    ui_.refreshRules();
    ui_.status(QCoreApplication::translate("MainWindow", "Added '%1' to rule '%2'.")
                   .arg(clean, ruleName));
}

void ConfigLoadSave::blockDomain(const QString& domain) {
    RuleConfig rule;
    rule.name = "Block " + domain.toStdString();
    rule.hostnames = {"*." + domain.toStdString(), domain.toStdString()};
    rule.action = "block";
    rule.blockMode = "nxdomain";
    session_.addRule(rule);
    ui_.refreshRules();
    ui_.info(QCoreApplication::translate("MainWindow", "Rule Added"),
             QCoreApplication::translate("MainWindow",
                                         "Rule created to block '%1' (mode: NXDOMAIN). It is part of your "
                                         "unsaved changes; use Save to persist it.").arg(domain));
}

void ConfigLoadSave::bypassDomain(const QString& domain) {
    RuleConfig rule;
    rule.name = "Bypass " + domain.toStdString();
    rule.hostnames = {"*." + domain.toStdString(), domain.toStdString()};
    rule.action = "bypass";
    session_.addRule(rule);
    ui_.refreshRules();
    ui_.info(QCoreApplication::translate("MainWindow", "Rule Added"),
             QCoreApplication::translate("MainWindow",
                                         "Rule created to bypass '%1' through system default adapter. It is "
                                         "part of your unsaved changes; use Save to persist it.").arg(domain));
}
