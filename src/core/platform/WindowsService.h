#pragma once
#include <string>
namespace service {
constexpr wchar_t kServiceName[] = L"9NSService";
constexpr wchar_t kServiceDisplayName[] = L"9NS Proxy Service";
constexpr wchar_t kServiceDescription[] = L"System-level secure DNS proxy with DoH, DoT, DNSCrypt, and rule routing.";
constexpr wchar_t kDriverServiceName[] = L"NineNsFlt";
enum class State {
    NotInstalled,
    Stopped,
    StartPending,
    Running,
    StopPending,
    Paused,
    Other
};

enum class StartType { Boot, System, Automatic, Manual, Disabled, Unknown };

struct Status {
    State state = State::Other;
    StartType startType = StartType::Unknown;
};
int runService();
bool installService(std::string& error);
bool uninstallService(std::string& error);
bool queryStatus(const wchar_t* name, Status& status, std::string& error);
bool startService(const wchar_t* name, std::string& error);
bool stopService(const wchar_t* name, std::string& error);
bool setAutomaticStart(const wchar_t* name, bool enabled, std::string& error);

}
