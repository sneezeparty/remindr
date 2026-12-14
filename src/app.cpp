// SPDX-License-Identifier: MIT
#include "app.h"
#include "appinfo.h"
#include "autostart.h"
#include "globalshortcut.h"
#include "kwinbridge.h"
#include "mainwindow.h"
#include "portal.h"
#include "settingsdialog.h"
#include "theme.h"
#include "x11above.h"

#include <KStatusNotifierItem>

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QMenu>
#include <QScreen>
#include <QUrl>
#include <QWindow>

namespace Remindr {

App::App(QObject *parent)
    : QObject(parent)
    , m_store(new TaskStore(this))
    , m_settings(new Settings(this))
{
}

SettingsDialog *App::settingsDialog() const
{
    return m_settingsDialog;
}

App::~App()
{
    delete m_window;
}

bool App::forwardToRunningInstance(const QStringList &args)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(AppId), QLatin1String(DBusPath), QLatin1String(AppId), QStringLiteral("Command"));
    msg.setArguments({args});
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 5000);
    return reply.type() == QDBusMessage::ReplyMessage;
}

bool App::start(const QStringList &args)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject(QLatin1String(DBusPath), this, QDBusConnection::ExportScriptableSlots);

    m_settings->load();
    Theme::apply(m_settings->appearance);

    QString err;
    if (!m_store->load(Paths::tasksFile(), &err))
        qWarning("remindr: could not load tasks: %s", qPrintable(err));
    connect(m_store, &TaskStore::changed, this, &App::onStoreChanged);

    m_kwin = new KWinBridge(this);
    if (!m_kwin->available() && X11Above::available())
        m_x11 = new X11Above(this);

    m_window = new MainWindow(this);
    m_window->resize(m_settings->windowSize);
    if (!isWayland() && m_settings->hasWindowPos)
        m_window->move(m_settings->windowPos);
    if (m_x11) {
        m_window->winId(); // create the native window so EWMH state can be set
        m_x11->setWindow(m_window->windowHandle());
        m_x11->setDecider([this](const QString &id) {
            return ShouldFloat(id, QString());
        });
    }

    setupTray();

    m_shortcut = new GlobalShortcut(this);
    connect(m_shortcut, &GlobalShortcut::activated, this, &App::toggleWindow);
    m_shortcut->start();

    // Export once at startup so the files exist / reflect any format change.
    persist();
    applyWindowPolicy();

    // Keep the stored login-item state in sync with reality (native only; the portal has no query API).
    if (!isFlatpak())
        m_settings->launchAtLogin = Autostart::isEnabledNative();

    handleArgs(args, true);
    return true;
}

void App::handleArgs(const QStringList &args, bool firstRun)
{
    if (args.contains(QLatin1String("--quit"))) {
        quit();
        return;
    }
    if (args.contains(QLatin1String("--hide"))) {
        hideWindow();
        return;
    }
    if (args.contains(QLatin1String("--toggle")) && !firstRun) {
        toggleWindow();
        return;
    }
    if (args.contains(QLatin1String("--settings"))) {
        showWindow();
        openSettings();
        return;
    }
    showWindow();
}

void App::Command(const QStringList &args)
{
    handleArgs(args, false);
}

void App::setupTray()
{
    if (m_tray) {
        m_tray->setStatus(m_settings->closeKeepsRunning ? KStatusNotifierItem::Active : KStatusNotifierItem::Passive);
        return;
    }
    m_tray = new KStatusNotifierItem(QLatin1String(AppId), this);
    m_tray->setTitle(QStringLiteral("Remindr"));
    m_tray->setCategory(KStatusNotifierItem::ApplicationStatus);
    m_tray->setStandardActionsEnabled(false);
    const QIcon icon = QIcon::fromTheme(QLatin1String(AppId), QIcon(QStringLiteral(":/local.remindr.tasks.svg")));
    if (QIcon::hasThemeIcon(QLatin1String(AppId)))
        m_tray->setIconByName(QLatin1String(AppId));
    else
        m_tray->setIconByPixmap(icon);
    m_tray->setToolTip(icon, QStringLiteral("Remindr"), tr("Click to show or hide"));
    m_tray->setStatus(m_settings->closeKeepsRunning ? KStatusNotifierItem::Active : KStatusNotifierItem::Passive);

    auto *menu = new QMenu();
    auto *toggle = menu->addAction(tr("Show/Hide Remindr"), this, &App::toggleWindow);
    toggle->setIcon(QIcon::fromTheme(QStringLiteral("view-visible")));
    menu->addAction(QIcon::fromTheme(QStringLiteral("configure")), tr("Settings…"), this, [this] {
        showWindow();
        openSettings();
    });
    menu->addSeparator();
    menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), tr("Quit"), this, &App::quit);
    m_tray->setContextMenu(menu);
    connect(m_tray, &KStatusNotifierItem::activateRequested, this, [this](bool, const QPoint &) {
        toggleWindow();
    });
}

void App::onStoreChanged()
{
    persist();
    if (m_window)
        m_window->rebuild();
}

void App::persist()
{
    QString err;
    if (!m_store->save(Paths::tasksFile(), &err))
        qWarning("remindr: saving tasks.json failed: %s", qPrintable(err));
    QString exportErr;
    const bool ok = writeExports(m_settings->effectiveExportFolder(), m_settings->exportFormats, *m_store, m_settings->sortOrder, &exportErr);
    // On failure we simply try again on the next change.
    const QString newErr = ok ? QString() : exportErr;
    if (newErr != m_exportError) {
        m_exportError = newErr;
        if (!ok)
            qWarning("remindr: writing saved files failed: %s", qPrintable(exportErr));
        Q_EMIT exportStatusChanged();
    }
}

void App::completeTask(const QString &id)
{
    const auto t = m_store->find(id);
    if (t && m_store->complete(id))
        m_window->showUndo(tr("Done: “%1”").arg(t->text));
}

void App::removeTask(const QString &id)
{
    const auto t = m_store->find(id);
    if (t && m_store->remove(id))
        m_window->showUndo(tr("Removed: “%1”").arg(t->text));
}

void App::deleteFolder(const QString &id)
{
    const auto f = m_store->findFolder(id);
    if (!f)
        return;
    int moved = 0;
    for (const Task &t : m_store->all())
        moved += t.isOpen() && t.folderId == id;
    if (!m_store->deleteFolder(id))
        return;
    QString msg = tr("Deleted folder “%1”").arg(f->name);
    if (moved == 1)
        msg = tr("Deleted folder “%1”. 1 task moved out.").arg(f->name);
    else if (moved > 1)
        msg = tr("Deleted folder “%1”. %2 tasks moved out.").arg(f->name).arg(moved);
    m_window->showUndo(msg);
}

void App::undo()
{
    if (m_store->undo())
        m_window->hideUndo();
}

void App::toggleWindow()
{
    if (m_window->isVisible() && !m_window->isMinimized())
        hideWindow();
    else
        showWindow();
}

void App::showWindow()
{
    if (m_window->isMinimized())
        m_window->showNormal();
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
    if (m_x11)
        m_x11->setWindow(m_window->windowHandle());
    if (m_x11 && m_appliedPolicy)
        m_x11->apply(std::get<0>(*m_appliedPolicy));
}

void App::hideWindow()
{
    if (m_settingsDialog)
        m_settingsDialog->close();
    m_window->hideAndRelease();
}

void App::quit()
{
    if (m_quitting)
        return;
    m_quitting = true;
    m_kwin->unload();
    QApplication::quit();
}

void App::openSettings()
{
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(this, m_window);
        m_settingsDialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_settingsDialog->show();
    m_settingsDialog->raise();
    m_settingsDialog->activateWindow();
}

void App::openExportFolder()
{
    const QString folder = m_settings->effectiveExportFolder();
    QDir().mkpath(folder);
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void App::chooseExportFolder(QWidget *parent)
{
    // Qt uses the FileChooser portal automatically inside Flatpak (and on Plasma), so this works sandboxed.
    const QString dir = QFileDialog::getExistingDirectory(parent, tr("Choose where Remindr keeps its files"), m_settings->effectiveExportFolder());
    if (dir.isEmpty())
        return;
    m_settings->exportFolder = dir;
    m_settings->commit();
    applySettings();
}

App::TopSupport App::topSupport() const
{
    if (m_kwin && m_kwin->available())
        return TopSupport::KWinScript;
    if (m_x11)
        return TopSupport::X11;
    return TopSupport::None;
}

bool App::captureExclusionSupported() const
{
    return m_kwin && m_kwin->available() && m_kwin->supportsCaptureExclusion();
}

void App::applyWindowPolicy()
{
    StayOnTop mode = m_settings->stayOnTop;
    if (topSupport() == TopSupport::None)
        mode = StayOnTop::Never;
    const auto policy = std::make_tuple(mode, m_settings->hideFromCapture);
    if (m_appliedPolicy == policy)
        return;
    m_appliedPolicy = policy;
    if (topSupport() == TopSupport::KWinScript)
        m_kwin->apply(mode, m_settings->hideFromCapture, true);
    else if (m_x11)
        m_x11->apply(mode);
}

void App::applySettings()
{
    Theme::apply(m_settings->appearance);
    setupTray();
    applyWindowPolicy();
    persist();
    if (m_window)
        m_window->rebuild();
}

void App::setLaunchAtLogin(bool on)
{
    Autostart::set(on, this, [this, on](bool ok, const QString &message) {
        if (ok)
            m_settings->launchAtLogin = on;
        else
            qWarning("remindr: %s", qPrintable(message));
        m_settings->commit();
    });
}

void App::refreshRunningApps()
{
    if (topSupport() == TopSupport::KWinScript) {
        m_kwin->reload(); // the script reports running app IDs when it starts
    } else if (m_x11) {
        m_runningApps = m_x11->runningApps();
        Q_EMIT runningAppsChanged();
    }
}

bool App::ShouldFloat(const QString &resourceClass, const QString &desktopFileName)
{
    if (m_settings->stayOnTop == StayOnTop::AboveAll)
        return true;
    if (m_settings->stayOnTop == StayOnTop::Never)
        return false;
    for (const QString &chosen : std::as_const(m_settings->chosenApps)) {
        if ((!desktopFileName.isEmpty() && chosen.compare(desktopFileName, Qt::CaseInsensitive) == 0)
            || (!resourceClass.isEmpty() && chosen.compare(resourceClass, Qt::CaseInsensitive) == 0))
            return true;
    }
    return false;
}

QString App::SavedPosition()
{
    if (!m_settings->hasWindowPos)
        return {};
    // Only restore onto a screen that still exists.
    const QPoint p = m_settings->windowPos;
    for (QScreen *s : QGuiApplication::screens()) {
        if (s->geometry().adjusted(-20, -20, -40, -40).contains(p))
            return QStringLiteral("%1,%2").arg(p.x()).arg(p.y());
    }
    return {};
}

void App::ReportGeometry(double x, double y, double, double)
{
    m_settings->windowPos = QPoint(qRound(x), qRound(y));
    m_settings->hasWindowPos = true;
    m_settings->save();
}

void App::rememberGeometry(const QSize &size, std::optional<QPoint> pos)
{
    m_settings->windowSize = size;
    if (pos) {
        m_settings->windowPos = *pos;
        m_settings->hasWindowPos = true;
    }
    m_settings->save();
}

QString App::Status()
{
    const char *top = topSupport() == TopSupport::KWinScript ? "kwin-script" : topSupport() == TopSupport::X11 ? "x11-ewmh" : "none";
    const char *sc = "pending";
    switch (m_shortcut->backend()) {
    case GlobalShortcut::Backend::Portal:
        sc = "portal";
        break;
    case GlobalShortcut::Backend::KGlobalAccel:
        sc = "kglobalaccel";
        break;
    case GlobalShortcut::Backend::Unavailable:
        sc = "unavailable";
        break;
    case GlobalShortcut::Backend::Pending:
        break;
    }
    return QStringLiteral("version=%1 sandbox=%2 platform=%3 stayOnTop=%4 shortcut=%5 trigger=%6 exportError=%7")
        .arg(QCoreApplication::applicationVersion(), isFlatpak() ? QStringLiteral("flatpak") : QStringLiteral("none"), QGuiApplication::platformName(),
             QLatin1String(top), QLatin1String(sc), m_shortcut->triggerDescription(), m_exportError.isEmpty() ? QStringLiteral("none") : m_exportError);
}

void App::ReportRunningApps(const QString &list)
{
    QStringList ids;
    const QStringList lines = list.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QString dfn = line.section(QLatin1Char('|'), 0, 0);
        const QString rc = line.section(QLatin1Char('|'), 1, 1);
        const QString id = !dfn.isEmpty() ? dfn : rc;
        if (!id.isEmpty() && !ids.contains(id, Qt::CaseInsensitive) && id != QLatin1String(AppId))
            ids.append(id);
    }
    if (ids != m_runningApps) {
        m_runningApps = ids;
        Q_EMIT runningAppsChanged();
    }
}

} // namespace Remindr
