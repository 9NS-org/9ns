#pragma once

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <vector>
#include "core/config/Config.h"

struct DeleteCandidate {
    QString id;
    QStringList dependents;
};


inline QStringList upstreamDependents(const Config& c, const std::string& name) {
    QStringList out;
    if (c.defaultTarget == name) out << QCoreApplication::translate("MainWindow", "the default target");
    for (const auto& p : c.pools) {
        for (const auto& s : p.servers) {
            if (s == name) {
                out << QCoreApplication::translate("MainWindow", "pool '%1'")
                           .arg(QString::fromStdString(p.name));
            }
        }
    }
    for (const auto& r : c.rules) {
        const std::string target = !r.target.empty() ? r.target : r.upstream;
        if (target == name) {
            out << QCoreApplication::translate("MainWindow", "rule '%1'")
                       .arg(QString::fromStdString(r.name));
        }
    }
    return out;
}


inline std::vector<DeleteCandidate> planUpstreamDeletion(const Config& c, const QStringList& ids) {
    std::vector<DeleteCandidate> out;
    out.reserve(static_cast<size_t>(ids.size()));
    for (const QString& id : ids) {
        DeleteCandidate d{id, {}};
        if (c.upstreams.size() <= 1) {
            d.dependents << QCoreApplication::translate("MainWindow", "the last upstream cannot be removed");
        } else {
            d.dependents = upstreamDependents(c, id.toStdString());
        }
        out.push_back(d);
    }
    return out;
}

inline QStringList poolDependents(const Config& c, const std::string& name) {
    QStringList out;
    if (c.defaultTarget == name) out << QCoreApplication::translate("MainWindow", "the default target");
    for (const auto& r : c.rules) {
        const std::string target = !r.target.empty() ? r.target : r.upstream;
        if (target == name) {
            out << QCoreApplication::translate("MainWindow", "rule '%1'")
                       .arg(QString::fromStdString(r.name));
        }
    }
    return out;
}

inline std::vector<DeleteCandidate> planPoolDeletion(const Config& c, const QStringList& ids) {
    std::vector<DeleteCandidate> out;
    out.reserve(static_cast<size_t>(ids.size()));
    for (const QString& id : ids) out.push_back(DeleteCandidate{id, poolDependents(c, id.toStdString())});
    return out;
}
