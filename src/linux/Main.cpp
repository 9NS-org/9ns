// Linux desktop entry point
#include "ui/shell/MainWindow.h"

#include "core/resolver/Engine.h"
#include "core/shared/Logger.h"
#include "linux/Profile.h"
#include "ui/theme/Localization.h"
#include "ui/theme/Theme.h"

#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QString>
#include <QTranslator>

#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts(NS9_VERSION);
        return 0;
    }


    if (geteuid() == 0) {
        std::fputs("9ns must not run as root; use the packaged 9ns.service instead\n", stderr);
        return 2;
    }
    std::signal(SIGPIPE, SIG_IGN);

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("9NS"));
    QApplication::setApplicationName(QStringLiteral("9NS"));
    QApplication::setApplicationVersion(QStringLiteral(NS9_VERSION));

    const QString dataDir =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/9ns");
    if (!QDir().mkpath(dataDir)) {
        std::fputs("cannot create the 9NS configuration directory\n", stderr);
        return 3;
    }

    QLockFile lock(dataDir + QStringLiteral("/9ns.lock"));
    if (!lock.tryLock(0)) {
        std::fputs("9NS is already running\n", stderr);
        return 4;
    }

    QTranslator translator;
    const QString language = Localization::preferredLanguage();
    if (Localization::loadTranslator(language, translator)) {
        app.installTranslator(&translator);
    }
    app.setLayoutDirection(Localization::layoutDirection(language));
    Theme::apply(app);

    Logger logger;
    Engine engine(logger, (std::filesystem::path(dataDir.toStdString()) / "dns-backup.json").native());
    MainWindow window(logger, engine, std::filesystem::path(dataDir.toStdString()) / "config.json");
    window.show();
    return app.exec();
}
