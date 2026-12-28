#pragma once
#include <QJsonObject>
#include <QPromise>
#include <QString>

namespace personal {
struct Target {
    QString address, user, fingerprint, id;
    int port = 22;
    QString domain;
    bool validDomain() const;
    bool valid() const;
};

struct Login {
    QByteArray password, key;
    bool agent = false;
    bool remember = false;
};
bool hasPassword(const Target& target);
bool forgetPassword(const Target& target);

enum class Action { Fingerprint, Check, Deploy, Health, Start, Stop, Restart, Remove, Settings, Tunnel };

struct Request {
    Target target;
    Login login;
    Action action;
    QString binary, digest;
    QJsonObject patch;
    quint16 localPort = 0;
    QString runtime, runtimeDigest;
};

struct Result {
    QString status, error;
    QJsonObject details;
};

class Remote {
public:
    virtual ~Remote() = default;
    virtual QByteArray execute(const QByteArray& command, const QByteArray& input = {}) = 0;
    virtual QByteArray forward(int port, const QByteArray& request) = 0;
    virtual void lock() = 0;
    virtual void beginRollback() {}
};

using Job = QPromise<Result>;
Result operate(Remote& remote, const Request& request, Job& job);
void run(Job& job, Request request);
}
