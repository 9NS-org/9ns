#include "ui/models/UpstreamTestFeedback.h"

#include <QCoreApplication>

namespace upstreamtest {

Feedback pendingFeedback(const UpstreamConfig& config) {
    Feedback feedback;
    feedback.id = QString::fromStdString(config.name);
    feedback.text = QCoreApplication::translate("MainWindow", "Testing…");
    feedback.status = Status::Neutral;
    return feedback;
}

std::optional<Feedback> completionFeedback(PingRequestTracker& requests, const PingResult& result,
                                            const std::vector<UpstreamConfig>& currentUpstreams) {
    if (!requests.accept(result, currentUpstreams)) {
        return std::nullopt;
    }
    Feedback feedback;
    feedback.id = QString::fromStdString(result.config.name);
    if (result.ok) {
        feedback.text = QCoreApplication::translate("MainWindow", "%1 ms").arg(result.rttMs);
        feedback.status = Status::Success;
    } else {
        feedback.text = QCoreApplication::translate("MainWindow", "Failed");
        feedback.status = Status::Failure;
    }
    return feedback;
}

}