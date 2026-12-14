// SPDX-License-Identifier: MIT
#include "settings.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>

namespace Remindr {

namespace Paths {

QString dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1Char('/') + QLatin1String(AppId);
}

QString configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + QLatin1String(AppId);
}

QString tasksFile()
{
    return dataDir() + QStringLiteral("/tasks.json");
}

QString defaultExportFolder()
{
    // Qt resolves DocumentsLocation from ~/.config/user-dirs.dirs, i.e. `xdg-user-dir DOCUMENTS`.
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty())
        docs = QDir::homePath() + QStringLiteral("/Documents");
    return docs + QStringLiteral("/Remindr");
}

} // namespace Paths

bool isFlatpak()
{
    static const bool v = QFile::exists(QStringLiteral("/.flatpak-info"));
    return v;
}

bool isWayland()
{
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

Settings::Settings(QObject *parent)
    : QObject(parent)
{
}

void Settings::load()
{
    QSettings s(Paths::configDir() + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    sortOrder = s.value(QStringLiteral("Tasks/sort")).toString() == QLatin1String("newest") ? SortOrder::NewestFirst : SortOrder::OldestFirst;
    const QString age = s.value(QStringLiteral("Tasks/age"), QStringLiteral("days")).toString();
    ageDisplay = age == QLatin1String("datetime") ? AgeDisplay::DateTime : age == QLatin1String("both") ? AgeDisplay::Both : AgeDisplay::Days;
    const QString ap = s.value(QStringLiteral("Appearance/mode"), QStringLiteral("system")).toString();
    appearance = ap == QLatin1String("light") ? Appearance::Light : ap == QLatin1String("dark") ? Appearance::Dark : Appearance::System;
    closeKeepsRunning = s.value(QStringLiteral("Window/closeKeepsRunning"), true).toBool();
    launchAtLogin = s.value(QStringLiteral("Window/launchAtLogin"), false).toBool();
    const QString top = s.value(QStringLiteral("Window/stayOnTop"), QStringLiteral("all")).toString();
    stayOnTop = top == QLatin1String("chosen") ? StayOnTop::ChosenApps : top == QLatin1String("never") ? StayOnTop::Never : StayOnTop::AboveAll;
    chosenApps = s.value(QStringLiteral("Window/chosenApps")).toStringList();
    hideFromCapture = s.value(QStringLiteral("Privacy/hideFromScreenCapture"), false).toBool();
    exportFolder = s.value(QStringLiteral("Files/folder")).toString();
    const QString fmt = s.value(QStringLiteral("Files/formats"), QStringLiteral("both")).toString();
    exportFormats = fmt == QLatin1String("md") ? ExportFormats::Markdown : fmt == QLatin1String("docx") ? ExportFormats::Docx : ExportFormats::Both;
    windowSize = s.value(QStringLiteral("Window/size"), QSize(340, 420)).toSize();
    hasWindowPos = s.contains(QStringLiteral("Window/pos"));
    windowPos = s.value(QStringLiteral("Window/pos")).toPoint();
}

void Settings::save() const
{
    QDir().mkpath(Paths::configDir());
    QSettings s(Paths::configDir() + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    s.setValue(QStringLiteral("Tasks/sort"), sortOrder == SortOrder::NewestFirst ? QStringLiteral("newest") : QStringLiteral("oldest"));
    s.setValue(QStringLiteral("Tasks/age"),
               ageDisplay == AgeDisplay::DateTime ? QStringLiteral("datetime") : ageDisplay == AgeDisplay::Both ? QStringLiteral("both") : QStringLiteral("days"));
    s.setValue(QStringLiteral("Appearance/mode"),
               appearance == Appearance::Light ? QStringLiteral("light") : appearance == Appearance::Dark ? QStringLiteral("dark") : QStringLiteral("system"));
    s.setValue(QStringLiteral("Window/closeKeepsRunning"), closeKeepsRunning);
    s.setValue(QStringLiteral("Window/launchAtLogin"), launchAtLogin);
    s.setValue(QStringLiteral("Window/stayOnTop"),
               stayOnTop == StayOnTop::ChosenApps ? QStringLiteral("chosen") : stayOnTop == StayOnTop::Never ? QStringLiteral("never") : QStringLiteral("all"));
    s.setValue(QStringLiteral("Window/chosenApps"), chosenApps);
    s.setValue(QStringLiteral("Privacy/hideFromScreenCapture"), hideFromCapture);
    s.setValue(QStringLiteral("Files/folder"), exportFolder);
    s.setValue(QStringLiteral("Files/formats"),
               exportFormats == ExportFormats::Markdown ? QStringLiteral("md") : exportFormats == ExportFormats::Docx ? QStringLiteral("docx") : QStringLiteral("both"));
    s.setValue(QStringLiteral("Window/size"), windowSize);
    if (hasWindowPos)
        s.setValue(QStringLiteral("Window/pos"), windowPos);
    s.sync();
}

QString Settings::effectiveExportFolder() const
{
    return exportFolder.isEmpty() ? Paths::defaultExportFolder() : exportFolder;
}

void Settings::commit()
{
    save();
    Q_EMIT changed();
}

} // namespace Remindr
