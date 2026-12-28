#pragma once
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "core/wire/DnsMessage.h"

namespace dnschecker {

struct Answer {
    QString name;
    QString type;
    uint32_t ttl = 0;
    QString value;
};

struct Question {
    QString owner;
    uint16_t type = 0;
    bool operator==(const Question&) const = default;
};

enum class InputKind {
    Host,
    IPv4,
    IPv6,
    Reverse,
};

struct Target {
    InputKind kind = InputKind::Host;
    QString host;
};

struct InputResult {
    bool ok = false;
    Target target;
    QString error;
};

struct PtrPlan {
    QVector<Question> questions;
    QString skippedReason;
};

struct QuestionStatus {
    enum class State {
        Ok,
        NoData,
        NxDomain,
        ServFail,
        Refused,
        Truncated,
        WrongResponse,
        Malformed,
        Timeout,
        Error,
    };

    Question question;
    State state = State::Error;
    QString detail;
    QVector<Answer> answers;
};

struct Result {
    QString host;
    QString resolver;
    QVector<QuestionStatus> statuses;
    QVector<Answer> rows;
    QString ptrSkipReason;
    bool complete = false;
};
InputResult parseInput(const QString& text);
QString reverseOwner(const QString& address, bool* ok = nullptr);
QVector<Question> planQuestions(const Target& target);
PtrPlan planPtrQuestions(const QVector<QString>& addresses);

}  // namespace

class DnsChecker : public QObject {
    Q_OBJECT

public:
    using Exchange =
        std::function<bool(const dns::Bytes& query, dns::Bytes& response, std::string& error)>;

    struct Endpoint {
        QString resolver;
        Exchange exchange;
    };
    using EndpointProvider = std::function<Endpoint()>;

    explicit DnsChecker(QObject* parent = nullptr);
    ~DnsChecker() override;

    DnsChecker(const DnsChecker&) = delete;
    DnsChecker& operator=(const DnsChecker&) = delete;
    void setEndpoint(Endpoint endpoint);
    void setEndpointProvider(EndpointProvider provider);
    void setMaxConcurrency(int count);
    void setDeadlineMs(int milliseconds);
    int maxConcurrency() const { return maxConcurrency_; }
    int deadlineMs() const { return deadlineMs_; }
    bool check(const QString& input);
    void cancel();
    bool running() const { return currentRun_ != nullptr; }
    const dnschecker::Result& lastResult() const { return lastResult_; }

signals:
    void started(const QString& host, const QString& resolver, int total);
    void progress(int completed, int total);
    void rejected(const QString& message);
    void finished(const dnschecker::Result& result);

private:
    friend class QuestionRunnable;

    struct Run {
        quint64 generation = 0;
        std::atomic<bool> cancelled{false};
        dnschecker::Target target;
        QString resolver;
        Exchange exchange;
        QVector<dnschecker::Question> questions;
        QVector<dnschecker::QuestionStatus> statuses;
        QVector<bool> done;
        int completed = 0;
        int phase = 1;
        bool finished = false;
        QString ptrSkipReason;
    };

    void enqueueQuestions(const std::shared_ptr<Run>& run, int firstIndex, int count);
    void onQuestionFinished(const std::shared_ptr<Run>& run, int index,
                             const dnschecker::QuestionStatus& status);
    void onDeadline();
    void finishRun(const std::shared_ptr<Run>& run);
    dnschecker::QuestionStatus evaluateReply(const dnschecker::Question& question,
                                              uint16_t id, bool exchangeOk,
                                              const dns::Bytes& response,
                                              const std::string& exchangeError) const;

    QThreadPool pool_;
    QTimer deadlineTimer_;
    Endpoint endpoint_;
    EndpointProvider endpointProvider_;
    int maxConcurrency_ = 4;
    int deadlineMs_ = 10000;
    quint64 generation_ = 0;
    uint16_t nextQueryId_ = 0;
    std::shared_ptr<Run> currentRun_;
    dnschecker::Result lastResult_;
};

Q_DECLARE_METATYPE(dnschecker::QuestionStatus)
Q_DECLARE_METATYPE(dnschecker::Result)
