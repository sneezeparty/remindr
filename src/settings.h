// SPDX-License-Identifier: MIT
#pragma once

#include "exporter.h"
#include "taskstore.h"

#include <QObject>
#include <QPoint>
#include <QSize>
#include <QStringList>

namespace Remindr {

inline constexpr auto AppId = "local.remindr.tasks";
inline constexpr auto DBusPath = "/Remindr";

enum class Appearance { System, Light, Dark };
enum class StayOnTop { AboveAll, ChosenApps, Never };

namespace Paths {
QString dataDir();     // $XDG_DATA_HOME/local.remindr.tasks
QString configDir();   // $XDG_CONFIG_HOME/local.remindr.tasks
QString tasksFile();   // dataDir()/tasks.json
QString defaultExportFolder(); // xdg-user-dir DOCUMENTS + /Remindr
}

bool isFlatpak();
bool isWayland();

class Settings : public QObject
{
    Q_OBJECT
public:
    explicit Settings(QObject *parent = nullptr);
    void load();
    void save() const;

    SortOrder sortOrder = SortOrder::OldestFirst;
    AgeDisplay ageDisplay = AgeDisplay::Days;
    Appearance appearance = Appearance::System;
    bool closeKeepsRunning = true;
    bool launchAtLogin = false;
    StayOnTop stayOnTop = StayOnTop::AboveAll;
    QStringList chosenApps; // app IDs (desktop file name or resource class)
    bool hideFromCapture = false;
    QString exportFolder;  // empty = default
    ExportFormats exportFormats = ExportFormats::Both;
    QSize windowSize = QSize(340, 420);
    QPoint windowPos;      // last known (global, logical) position; null = unknown
    bool hasWindowPos = false;

    QString effectiveExportFolder() const;

    // Call after changing fields; persists and notifies listeners.
    void commit();

Q_SIGNALS:
    void changed();
};

} // namespace Remindr
