#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <string>

#include <QApplication>
#include <QEventLoop>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include "core/config/Config.h"
#include "core/resolver/Engine.h"
#include "core/shared/Logger.h"
#include "ui/shell/MainWindow.h"
#include "ui/theme/Theme.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

double processCpuSeconds() {
#ifdef _WIN32
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0;
    auto toSeconds = [](const FILETIME& t) {
        ULARGE_INTEGER v{};
        v.LowPart = t.dwLowDateTime;
        v.HighPart = t.dwHighDateTime;
        return static_cast<double>(v.QuadPart) / 1e7;
    };
    return toSeconds(kernel) + toSeconds(user);
#else
    return 0;
#endif
}

}  // namespace

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    int seconds = 600;
    bool json = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--seconds" && i + 1 < argc) seconds = std::stoi(argv[++i]);
        else if (arg == "--json") json = true;
        else {
            std::cerr << "usage: app_perf_harness_gui [--seconds N] [--json]\n";
            return 2;
        }
    }

#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }
#endif
    QApplication::setOrganizationName(QStringLiteral("9NS"));
    QApplication::setApplicationName(QStringLiteral("9NS"));
    Theme::apply(application);
    QTemporaryDir dir;
    if (!dir.isValid()) {
        std::cerr << "cannot create temporary directory\n";
        return 1;
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());

    Logger logger;
    Engine engine(logger, (dir.path() + "/dns-backup.json").toStdString());
    const std::filesystem::path configPath =
        std::filesystem::path(dir.path().toStdString()) / "config.json";
    saveConfig(configPath, [&] {
        Config config = defaultConfig();
        config.firstStartWizard = true;
        ensureDefaultRule(config);
        return config;
    }());

    MainWindow window(logger, engine, configPath);
    window.show();
    QEventLoop settle;
    QTimer::singleShot(1000, &settle, &QEventLoop::quit);
    settle.exec();

    const double cpuBefore = processCpuSeconds();
    const auto start = std::chrono::steady_clock::now();
    QEventLoop loop;
    QTimer::singleShot(seconds * 1000, &loop, &QEventLoop::quit);
    loop.exec();
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double cpu = processCpuSeconds() - cpuBefore;
    const double percent = elapsed > 0 ? cpu / elapsed * 100.0 : 0.0;

    window.close();
    if (json) {
        std::cout << "{\"idle_cpu_app_window_percent\": " << std::fixed << std::setprecision(4)
                  << percent << ", \"seconds\": " << elapsed << "}\n";
    } else {
        std::cout << "GUI idle over " << elapsed << " s: " << std::fixed << std::setprecision(4)
                  << percent << "% of one core\n";
    }
    return 0;
}
