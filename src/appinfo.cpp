// SPDX-License-Identifier: MIT
#include "appinfo.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QStandardPaths>
#include <QTextStream>

namespace Remindr::AppInfo {

static QStringList appDirs()
{
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    // Inside Flatpak the host's lists aren't in XDG_DATA_DIRS; these are visible if exposed.
    dirs << QStringLiteral("/run/host/usr/share/applications") << QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications")
         << QStringLiteral("/var/lib/flatpak/exports/share/applications");
    return dirs;
}

static bool readEntry(const QString &file, QString *name, QString *icon)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    QTextStream ts(&f);
    bool inMain = false;
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (inMain)
                break;
            inMain = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        if (!inMain)
            continue;
        if (line.startsWith(QLatin1String("Name=")) && name->isEmpty())
            *name = line.mid(5);
        else if (line.startsWith(QLatin1String("Icon=")) && icon->isEmpty())
            *icon = line.mid(5);
    }
    return !name->isEmpty();
}

static QString prettify(QString id)
{
    // "com.slack.Slack" -> "Slack", "org.mozilla.firefox" -> "Firefox", "google-chrome" -> "Google Chrome"
    if (id.count(QLatin1Char('.')) >= 2)
        id = id.section(QLatin1Char('.'), -1);
    id.replace(QLatin1Char('-'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
    QStringList words = id.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (QString &w : words)
        w[0] = w[0].toUpper();
    return words.join(QLatin1Char(' '));
}

Info lookup(const QString &id)
{
    static QHash<QString, Info> cache;
    if (auto it = cache.constFind(id); it != cache.constEnd())
        return *it;
    Info info{id, {}, {}};
    QString iconName;
    const QStringList candidates{id, id.toLower()};
    for (const QString &dir : appDirs()) {
        for (const QString &c : candidates) {
            const QString file = dir + QLatin1Char('/') + c + QStringLiteral(".desktop");
            if (QFile::exists(file) && readEntry(file, &info.name, &iconName))
                goto found;
        }
    }
found:
    if (info.name.isEmpty())
        info.name = prettify(id);
    info.icon = QIcon::fromTheme(iconName.isEmpty() ? id.toLower() : iconName, QIcon::fromTheme(QStringLiteral("application-x-executable")));
    cache.insert(id, info);
    return info;
}

} // namespace Remindr::AppInfo
