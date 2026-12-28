#pragma once
#include <QString>
#include <optional>
#include <vector>
#include "core/config/Config.h"
#include "ui/models/ResolverJobs.h"

namespace upstreamtest {

enum class Status {
    Neutral,
    Success,
    Failure,
};

struct Feedback {
    QString id;
    QString text;
    Status status = Status::Failure;
};
Feedback pendingFeedback(const UpstreamConfig& config);
std::optional<Feedback> completionFeedback(PingRequestTracker& requests, const PingResult& result,
                                            const std::vector<UpstreamConfig>& currentUpstreams);

}
