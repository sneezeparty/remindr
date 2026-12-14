// SPDX-License-Identifier: MIT
#include "autostart.h"
#include "portal.h"
#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace Remindr::Autostart {

QString autostartFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/") + QLatin1String(AppId)
        + QStringLiteral(".desktop");
}

bool isEnabledNative()
{
    return QFile::exists(autostartFile());
}

static QString execCommand()
{
    // AppImages must be relaunched through the AppImage, not the extracted binary.
    const QString appimage = qEnvironmentVariable("APPIMAGE");
    QString exe = !appimage.isEmpty() ? appimage : QCoreApplication::applicationFilePath();
    if (exe.contains(QLatin1Char(' ')))
        exe = QLatin1Char('"') + exe + QLatin1Char('"');
    // Built and run inside a distrobox: the binary only works in there, so start it through distrobox.
    const QString container = qEnvironmentVariable("CONTAINER_ID");
    if (!container.isEmpty() && QFile::exists(QStringLiteral("/run/.containerenv")))
        return QStringLiteral("distrobox enter %1 -- %2 --autostart").arg(container, exe);
    return exe + QStringLiteral(" --autostart");
}

void set(bool enabled, QObject *context, std::function<void(bool, const QString &)> cb)
{
    if (isFlatpak()) {
        QVariantMap opts{
            {QStringLiteral("reason"), QCoreApplication::translate("Autostart", "Start Remindr when you log in")},
            {QStringLiteral("autostart"), enabled},
            {QStringLiteral("commandline"), QStringList{QStringLiteral("remindr"), QStringLiteral("--autostart")}},
            {QStringLiteral("dbus-activatable"), false},
        };
        Portal::request(QStringLiteral("org.freedesktop.portal.Background"), QStringLiteral("RequestBackground"), {QString(), opts}, context,
                        [cb, enabled](uint code, const QVariantMap &results) {
                            const bool granted = code == 0 && results.value(QStringLiteral("autostart"), enabled).toBool() == enabled;
                            cb(granted,
                               granted ? QString()
                                       : QCoreApplication::translate("Autostart", "The desktop didn't allow Remindr to change its login item."));
                        });
        return;
    }

    const QString path = autostartFile();
    if (!enabled) {
        const bool ok = !QFile::exists(path) || QFile::remove(path);
        cb(ok, ok ? QString() : QCoreApplication::translate("Autostart", "Couldn't remove %1").arg(path));
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    const QByteArray content = QStringLiteral(
                                   "[Desktop Entry]\n"
                                   "Type=Application\n"
                                   "Name=Remindr\n"
                                   "Comment=Small task window that stays visible while you work\n"
                                   "Exec=%1\n"
                                   "Icon=local.remindr.tasks\n"
                                   "Terminal=false\n"
                                   "X-GNOME-Autostart-enabled=true\n"
                                   "X-KDE-autostart-phase=2\n")
                                   .arg(execCommand())
                                   .toUtf8();
    const bool ok = f.open(QIODevice::WriteOnly) && f.write(content) == content.size() && f.commit();
    cb(ok, ok ? QString() : QCoreApplication::translate("Autostart", "Couldn't write %1").arg(path));
}

} // namespace Remindr::Autostart
