#pragma once
#include <functional>
#include <string>
#include <utility>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include "core/config/Config.h"
#include "ui/models/ResolverJobs.h"
class ServerTester : public QObject {
    Q_OBJECT
public:
    struct Ui {
        std::function<const std::vector<UpstreamConfig>&()> currentUpstreams;
        std::function<std::string()> testHostname;
        std::function<int()> concurrentChecks;
        std::function<void(const QString& id, const QString& status, bool failed)> setUpstreamStatus;
        std::function<void(const QString& title, const QString& text)> showInfoBox;
    };

    explicit ServerTester(Ui ui, QObject* parent = nullptr);

    void testUpstreams(const QStringList& ids);
    void cancelPending();

private:
    void onPingFinished(const PingResult& result);

    Ui ui_;
    ResolverJobs* jobs_ = nullptr;
    PingRequestTracker pingRequests_;
    QSet<QString> bulkTestPending_;
    QHash<QString, bool> bulkTestResults_;
};
