// Headless 9NS resolver for the systemd service. 
#include "core/resolver/Engine.h"
#include "core/shared/Logger.h"
#include "core/resolver/Resolver.h"
#include "linux/Profile.h"

#include <QCoreApplication>
#include <QString>

#include <systemd/sd-daemon.h>
#include <systemd/sd-login.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <pthread.h>
#include <string>
#include <sys/types.h>
#include <unistd.h>

namespace {

int usage() {
    std::fputs("usage: 9nsd --check <config.json> | 9nsd --serve <config.json>\n", stderr);
    return 2;
}

bool isRoot() {
    return geteuid() == 0;
}
bool serviceCredential(const std::filesystem::path& path) {
    const char* directory = std::getenv("CREDENTIALS_DIRECTORY");
    if (!directory || path != std::filesystem::path(directory) / "config.json") return false;
    char* unit = nullptr;
    if (sd_pid_get_unit(0, &unit) < 0) return false;
    const bool managed = unit && std::strcmp(unit, "9ns.service") == 0;
    std::free(unit);
    return managed;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts(NS9_VERSION);
        return 0;
    }
    if (argc != 3) return usage();
    const std::string mode = argv[1];
    if (mode != "--check" && mode != "--serve") return usage();

    const std::filesystem::path configPath = std::filesystem::path(argv[2]);
    if (configPath.empty() || !std::filesystem::exists(configPath)) {
        std::fputs("9nsd: configuration file not found\n", stderr);
        return 1;
    }
    sigset_t waitSet{};
    if (mode == "--serve") {
        sigemptyset(&waitSet);
        sigaddset(&waitSet, SIGTERM);
        sigaddset(&waitSet, SIGINT);
        const int maskResult = pthread_sigmask(SIG_BLOCK, &waitSet, nullptr);
        if (maskResult != 0) {
            std::fprintf(stderr, "9nsd: pthread_sigmask: %s\n", std::strerror(maskResult));
            return 1;
        }
    }

    QCoreApplication app(argc, argv);
    Logger logger;
    try {
        Config config = loadConfig(configPath);
        checkLinuxProfile(config, isRoot() || serviceCredential(configPath));
        if (mode == "--check") {
            Resolver checked(config, logger);
            std::puts("configuration OK");
            return 0;
        }

        std::signal(SIGPIPE, SIG_IGN);
        Engine engine(logger, (configPath.parent_path() / "dns-backup.json").native());
        config.systemDns = false;  // Host routing belongs exclusively to 9ns-dns.service.
        engine.start(config);
        sd_notify(0, "READY=1");

        int received = 0;
        const int waitResult = sigwait(&waitSet, &received);
        sd_notify(0, "STOPPING=1");
        engine.stop();
        if (waitResult != 0) {
            std::fprintf(stderr, "9nsd: sigwait: %s\n", std::strerror(waitResult));
            return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "9nsd: %s\n", error.what());
        return 1;
    }
}