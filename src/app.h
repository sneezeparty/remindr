// SPDX-License-Identifier: MIT
#pragma once

#include "settings.h"
#include "taskstore.h"

#include <QObject>
#include <QPointer>
#include <optional>

class KStatusNotifierItem;

namespace Remindr {

class MainWindow;
class SettingsDialog;
class KWinBridge;
class X11Above;
class GlobalShortcut;

// Application controller. Also Remindr's D-Bus interface (local.remindr.tasks at /Remindr), used for
// single-instance commands (`remindr --toggle`) and by the KWin helper script.
class App : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.remindr.tasks")
public:
    explicit App(QObject *parent = nullptr);
    ~App() override;

    // Returns false if another instance is already running (the command was forwarded to it).
    static bool forwardToRunningInstance(const QStringList &args);
    bool start(const QStringList &args);

    TaskStore *store() const { return m_store; }
    Settings *settings() const { return m_settings; }
    GlobalShortcut *shortcut() const { return m_shortcut; }
    KWinBridge *kwin() const { return m_kwin; }
    MainWindow *window() const { return m_window; }
    SettingsDialog *settingsDialog() const;

    // Stay-on-top capability, for the Settings UI.
    enum class TopSupport { KWinScript, X11, None };
    TopSupport topSupport() const;
    bool captureExclusionSupported() const;

    QStringList runningApps() const { return m_runningApps; }
    void refreshRunningApps();
    QString lastExportError() const { return m_exportError; }

    void rememberGeometry(const QSize &size, std::optional<QPoint> pos);
    void applySettings(); // after any Settings change
    void setLaunchAtLogin(bool on);
    void chooseExportFolder(QWidget *parent);

public Q_SLOTS:
    void toggleWindow();
    void showWindow();
    void hideWindow();
    void openSettings();
    void openExportFolder();
    void undo();
    void quit();
    void completeTask(const QString &id);
    void removeTask(const QString &id);
    void deleteFolder(const QString &id);

    // ---- D-Bus API ----
    Q_SCRIPTABLE void Toggle() { toggleWindow(); }
    Q_SCRIPTABLE void Show() { showWindow(); }
    Q_SCRIPTABLE void Hide() { hideWindow(); }
    Q_SCRIPTABLE void Quit() { quit(); }
    Q_SCRIPTABLE void Command(const QStringList &args);
    // Called by the KWin script with ONLY the active window's app IDs. Returns whether Remindr should float.
    Q_SCRIPTABLE bool ShouldFloat(const QString &resourceClass, const QString &desktopFileName);
    Q_SCRIPTABLE QString SavedPosition();
    Q_SCRIPTABLE void ReportGeometry(double x, double y, double width, double height);
    Q_SCRIPTABLE void ReportRunningApps(const QString &list);
    // Diagnostics: how the global shortcut and stay-on-top are currently provided.
    Q_SCRIPTABLE QString Status();

Q_SIGNALS:
    void runningAppsChanged();
    void exportStatusChanged();

private:
    void onStoreChanged();
    void persist();
    void setupTray();
    void applyWindowPolicy();
    void handleArgs(const QStringList &args, bool firstRun);

    TaskStore *m_store;
    Settings *m_settings;
    MainWindow *m_window = nullptr;
    QPointer<SettingsDialog> m_settingsDialog;
    KStatusNotifierItem *m_tray = nullptr;
    KWinBridge *m_kwin = nullptr;
    X11Above *m_x11 = nullptr;
    GlobalShortcut *m_shortcut = nullptr;
    QStringList m_runningApps;
    QString m_exportError;
    bool m_quitting = false;
    // Last applied values, to avoid needless KWin script reloads.
    std::optional<std::tuple<StayOnTop, bool>> m_appliedPolicy;
};

} // namespace Remindr
