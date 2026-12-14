// SPDX-License-Identifier: MIT
#include "kwinbridge.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QTimer>
#include <QFileInfo>
#include <memory>

namespace Remindr {

static constexpr auto KWinService = "org.kde.KWin";
static constexpr auto PluginName = "local.remindr.tasks";

static QDBusMessage kwinCall(const QString &path, const QString &iface, const QString &method, const QVariantList &args = {})
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(KWinService), path, iface, method);
    msg.setArguments(args);
    return QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
}

KWinBridge::KWinBridge(QObject *parent)
    : QObject(parent)
{
    probe();
}

KWinBridge::~KWinBridge()
{
    unload();
}

void KWinBridge::probe()
{
    if (qEnvironmentVariableIsSet("REMINDR_NO_KWIN"))
        return;
    auto *iface = QDBusConnection::sessionBus().interface();
    if (!iface || !iface->isServiceRegistered(QLatin1String(KWinService)))
        return;
    const QDBusMessage r = kwinCall(QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("isScriptLoaded"),
                                    {QLatin1String(PluginName)});
    m_available = r.type() == QDBusMessage::ReplyMessage;
    if (!m_available)
        return;
    // Window.excludeFromCapture is honoured by KWin's screencast and screenshot plugins since Plasma 6.6.
    // The script checks the property exists before setting it, so older KWins simply ignore the setting.
    m_captureExclusion = true;
}

QString KWinBridge::scriptPath() const
{
    // Inside Flatpak this is ~/.var/app/<id>/data/..., which is the same path on the host, so KWin can read it.
    return Paths::dataDir() + QStringLiteral("/kwin/remindr-kwin.js");
}

void KWinBridge::apply(StayOnTop mode, bool excludeFromCapture, bool restorePosition)
{
    m_mode = mode;
    m_exclude = excludeFromCapture;
    m_restore = restorePosition;
    reload();
}

void KWinBridge::reload()
{
    if (!m_available)
        return;
    QFile tmpl(QStringLiteral(":/kwin-script.js"));
    if (!tmpl.open(QIODevice::ReadOnly))
        return;
    QString js = QString::fromUtf8(tmpl.readAll());
    js.replace(QLatin1String("@MODE@"),
               m_mode == StayOnTop::AboveAll ? QStringLiteral("all") : m_mode == StayOnTop::ChosenApps ? QStringLiteral("chosen") : QStringLiteral("never"));
    js.replace(QLatin1String("@EXCLUDE@"), m_exclude ? QStringLiteral("true") : QStringLiteral("false"));
    js.replace(QLatin1String("@RESTORE@"), m_restore ? QStringLiteral("true") : QStringLiteral("false"));

    QDir().mkpath(QFileInfo(scriptPath()).absolutePath());
    QSaveFile f(scriptPath());
    if (!f.open(QIODevice::WriteOnly) || f.write(js.toUtf8()) < 0 || !f.commit()) {
        qWarning("remindr: cannot write KWin script: %s", qPrintable(f.errorString()));
        return;
    }
    unload();
    // KWin deletes unloaded scripts lazily, so the plugin name may stay taken briefly: retry a few times.
    const int gen = ++m_generation;
    auto attempt = std::make_shared<std::function<void(int)>>();
    *attempt = [this, gen, attempt](int tries) {
        if (gen != m_generation)
            return;
        if (loadNow() || tries <= 0)
            return;
        QTimer::singleShot(60, this, [attempt, tries] {
            (*attempt)(tries - 1);
        });
    };
    (*attempt)(15);
}

bool KWinBridge::loadNow()
{
    const QDBusMessage r = kwinCall(QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("loadScript"),
                                    {scriptPath(), QLatin1String(PluginName)});
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty())
        return false;
    const int id = r.arguments().first().toInt();
    if (id < 0)
        return false;
    const QDBusMessage run = kwinCall(QStringLiteral("/Scripting/Script%1").arg(id), QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run"));
    if (run.type() != QDBusMessage::ReplyMessage)
        kwinCall(QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("start"));
    m_loaded = true;
    return true;
}

void KWinBridge::unload()
{
    if (!m_available)
        return;
    kwinCall(QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"), {QLatin1String(PluginName)});
    m_loaded = false;
}

} // namespace Remindr
