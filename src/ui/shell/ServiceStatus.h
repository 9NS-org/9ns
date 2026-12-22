#pragma once
#include <QString>
struct ServiceStatus {
    enum class State {
        Unavailable,
        NotInstalled,
        Stopped,
        Starting,
        Running,
        Stopping,
        Paused,
        Unknown
    };
    State state = State::Unavailable;
    bool queryOk = false;
    bool installed = false;
    bool running = false;
    bool autostartEnabled = false;
    QString stateText;
    QString startTypeText;
    QString summary;
    QString footerText;
    QString error;
};
