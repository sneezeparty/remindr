// SPDX-License-Identifier: MIT
#include "app.h"
#include "portal.h"
#include "settings.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QIcon>

using namespace Remindr;

int main(int argc, char *argv[])
{
    QApplication::setApplicationName(QStringLiteral("remindr"));
    QApplication::setApplicationDisplayName(QStringLiteral("Remindr"));
    QApplication::setApplicationVersion(QStringLiteral(REMINDR_VERSION));
    QApplication::setDesktopFileName(QLatin1String(AppId)); // Wayland app_id; the KWin script matches on it
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    QApplication::setWindowIcon(QIcon::fromTheme(QLatin1String(AppId), QIcon(QStringLiteral(":/local.remindr.tasks.svg"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("A small task window that stays visible while you work."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
        {QStringLiteral("toggle"), QStringLiteral("Show or hide the window of the running Remindr.")},
        {QStringLiteral("show"), QStringLiteral("Show the window.")},
        {QStringLiteral("hide"), QStringLiteral("Hide the window (Remindr keeps running).")},
        {QStringLiteral("settings"), QStringLiteral("Open Settings.")},
        {QStringLiteral("quit"), QStringLiteral("Quit the running Remindr.")},
        {QStringLiteral("autostart"), QStringLiteral("Used by the login item.")},
    });
    parser.process(app);

    QStringList cmd;
    for (const char *opt : {"toggle", "show", "hide", "settings", "quit", "autostart"})
        if (parser.isSet(QLatin1String(opt)))
            cmd << QStringLiteral("--") + QLatin1String(opt);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCritical("remindr: no D-Bus session bus");
        return 1;
    }
    // Single instance: whoever owns local.remindr.tasks is the running copy.
    if (!bus.registerService(QLatin1String(AppId))) {
        if (App::forwardToRunningInstance(cmd))
            return 0;
        qCritical("remindr: another instance owns %s but did not answer", AppId);
        return 1;
    }
    if (cmd.contains(QLatin1String("--quit")))
        return 0; // nothing running to quit

    // Tell the portal who we are when not sandboxed, so GlobalShortcuts/Background know our app ID.
    if (!isFlatpak())
        Portal::registerHostApp(QLatin1String(AppId));

    App remindr;
    remindr.start(cmd);
    return app.exec();
}
