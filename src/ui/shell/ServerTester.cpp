#include "ui/shell/ServerTester.h"
#include <algorithm>
#include <utility>
#include <QCoreApplication>
#include <QPair>
#include <QVector>
#include "ui/models/ServerProbe.h"
#include "ui/models/ServerTestSummary.h"

ServerTester::ServerTester(Ui ui, QObject* parent)
    : QObject(parent), ui_(std::move(ui)) {
    jobs_ = new ResolverJobs(serverProbe(ui_.testHostname()), this);
    connect(jobs_, &ResolverJobs::pingFinished, this, &ServerTester::onPingFinished);
}

void ServerTester::cancelPending() {
    pingRequests_.clear();
    if (jobs_) {
        jobs_->cancelAll();
    }
}

void ServerTester::testUpstreams(const QStringList& ids) {
    if (ids.isEmpty()) return;
    jobs_->setConcurrentChecks(ui_.concurrentChecks());
    jobs_->setProbe(serverProbe(ui_.testHostname()));
    bulkTestPending_.clear();
    bulkTestResults_.clear();
    const auto& upstreams = ui_.currentUpstreams();
    for (const QString& id : ids) {
        const auto it = std::find_if(upstreams.begin(), upstreams.end(),
                                     [&](const UpstreamConfig& u) {
                                         return QString::fromStdString(u.name) == id;
                                     });
        if (it == upstreams.end()) continue;
        ui_.setUpstreamStatus(id, QCoreApplication::translate("MainWindow", "Testing…"), false);
        bulkTestPending_.insert(id);
        jobs_->startPing(*it, pingRequests_.begin(*it));
    }
}

void ServerTester::onPingFinished(const PingResult& result) {
    const auto& upstreams = ui_.currentUpstreams();
    if (!pingRequests_.accept(result, upstreams)) {
        return;
    }
    const QString id = QString::fromStdString(result.config.name);
    bool exists = false;
    for (const auto& up : upstreams) {
        if (up.name == result.config.name) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        return;
    }
    if (result.ok) {
        ui_.setUpstreamStatus(id, QCoreApplication::translate("MainWindow", "%1 ms").arg(result.rttMs), false);
    } else {
        ui_.setUpstreamStatus(id, QCoreApplication::translate("MainWindow", "Failed"), true);
    }
    if (!bulkTestPending_.remove(id)) return;
    bulkTestResults_.insert(id, result.ok);
    if (!bulkTestPending_.isEmpty()) return;
    QVector<QPair<QString, bool>> summary;
    summary.reserve(bulkTestResults_.size());
    for (auto it = bulkTestResults_.cbegin(); it != bulkTestResults_.cend(); ++it) {
        summary.append({it.key(), it.value()});
    }
    ui_.showInfoBox(QCoreApplication::translate("MainWindow", "Server Test"), summarizeTestResults(summary));
}
