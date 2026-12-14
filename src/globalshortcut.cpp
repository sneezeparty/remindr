// SPDX-License-Identifier: MIT
#include "globalshortcut.h"
#include "portal.h"
#include "settings.h"

#include <KGlobalAccel>

#include <QAction>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QKeySequence>

namespace {

struct PortalShortcut {
    QString id;
    QVariantMap data;
};
using PortalShortcuts = QList<PortalShortcut>;

QDBusArgument &operator<<(QDBusArgument &arg, const PortalShortcut &s)
{
    arg.beginStructure();
    arg << s.id << s.data;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalShortcut &s)
{
    arg.beginStructure();
    arg >> s.id >> s.data;
    arg.endStructure();
    return arg;
}

} // namespace

Q_DECLARE_METATYPE(PortalShortcut)
Q_DECLARE_METATYPE(PortalShortcuts)

namespace Remindr {

static constexpr auto Iface = "org.freedesktop.portal.GlobalShortcuts";

GlobalShortcut::GlobalShortcut(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<PortalShortcuts>();
}

void GlobalShortcut::start()
{
    if (qEnvironmentVariableIsSet("REMINDR_NO_PORTAL_SHORTCUT")) {
        startKGlobalAccel();
        return;
    }
    startPortal();
}

QString GlobalShortcut::statusText() const
{
    switch (m_backend) {
    case Backend::Pending:
        return tr("Registering the shortcut…");
    case Backend::Portal:
        return tr("Registered through the desktop's Global Shortcuts portal%1.")
            .arg(m_trigger.isEmpty() ? QString() : tr(" (currently %1)").arg(m_trigger));
    case Backend::KGlobalAccel:
        return tr("Registered with KDE global shortcuts%1.").arg(m_trigger.isEmpty() ? QString() : tr(" (currently %1)").arg(m_trigger));
    case Backend::Unavailable:
        return tr("This desktop doesn't offer a way for apps to register global shortcuts.");
    }
    return {};
}

void GlobalShortcut::setBackend(Backend b)
{
    m_backend = b;
    Q_EMIT backendChanged();
}

void GlobalShortcut::startPortal()
{
    m_portalVersion = Portal::interfaceVersion(QLatin1String(Iface));
    if (m_portalVersion == 0) {
        startKGlobalAccel();
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(QLatin1String(Portal::Service), QLatin1String(Portal::Path), QLatin1String(Iface), QStringLiteral("Activated"), this,
                SLOT(onPortalActivated(QDBusObjectPath, QString, qulonglong, QVariantMap)));
    bus.connect(QLatin1String(Portal::Service), QLatin1String(Portal::Path), QLatin1String(Iface), QStringLiteral("ShortcutsChanged"), this,
                SLOT(onPortalShortcutsChanged(QDBusMessage)));

    QVariantMap opts{{QStringLiteral("session_handle_token"), Portal::newToken()}};
    Portal::request(QLatin1String(Iface), QStringLiteral("CreateSession"), {opts}, this, [this](uint code, const QVariantMap &results) {
        m_session = results.value(QStringLiteral("session_handle")).toString();
        if (code != 0 || m_session.isEmpty()) {
            qWarning("remindr: GlobalShortcuts CreateSession failed (%u), falling back to KGlobalAccel", code);
            startKGlobalAccel();
            return;
        }
        // If the shortcut was bound in an earlier run, don't ask again.
        Portal::request(QLatin1String(Iface), QStringLiteral("ListShortcuts"), {QVariant::fromValue(QDBusObjectPath(m_session)), QVariantMap()}, this,
                        [this](uint code, const QVariantMap &results) {
                            bool found = false;
                            if (code == 0 && results.contains(QStringLiteral("shortcuts"))) {
                                const QDBusArgument arg = results.value(QStringLiteral("shortcuts")).value<QDBusArgument>();
                                PortalShortcuts list;
                                arg >> list;
                                for (const PortalShortcut &s : std::as_const(list)) {
                                    if (s.id == QLatin1String(ShortcutId)) {
                                        found = true;
                                        m_trigger = s.data.value(QStringLiteral("trigger_description")).toString();
                                    }
                                }
                            }
                            if (found)
                                setBackend(Backend::Portal);
                            else
                                bindPortal();
                        });
    });
}

void GlobalShortcut::bindPortal()
{
    PortalShortcuts list;
    list.append({QLatin1String(ShortcutId),
                 {{QStringLiteral("description"), tr("Show or hide Remindr")}, {QStringLiteral("preferred_trigger"), QLatin1String(DefaultTrigger)}}});
    Portal::request(QLatin1String(Iface), QStringLiteral("BindShortcuts"),
                    {QVariant::fromValue(QDBusObjectPath(m_session)), QVariant::fromValue(list), QString(), QVariantMap()}, this,
                    [this](uint code, const QVariantMap &results) {
                        if (code == 0) {
                            if (results.contains(QStringLiteral("shortcuts")))
                                readTrigger(results.value(QStringLiteral("shortcuts")).value<QDBusArgument>());
                            setBackend(Backend::Portal);
                        } else if (code == 1) {
                            // The user declined in the portal dialog: respect that, don't sneak in via KGlobalAccel.
                            setBackend(Backend::Unavailable);
                        } else {
                            startKGlobalAccel();
                        }
                    }, 5 * 60 * 1000);
}

void GlobalShortcut::readTrigger(const QDBusArgument &arg)
{
    PortalShortcuts list;
    arg >> list;
    for (const PortalShortcut &s : std::as_const(list))
        if (s.id == QLatin1String(ShortcutId))
            m_trigger = s.data.value(QStringLiteral("trigger_description")).toString();
}

void GlobalShortcut::onPortalActivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
    if (session.path() == m_session && id == QLatin1String(ShortcutId))
        Q_EMIT activated();
}

void GlobalShortcut::onPortalShortcutsChanged(const QDBusMessage &msg)
{
    // (o session_handle, a(sa{sv}) shortcuts). QtDBus can't deliver a raw QDBusArgument to a slot, so unpack here.
    const QVariantList args = msg.arguments();
    if (args.size() < 2 || args.at(0).value<QDBusObjectPath>().path() != m_session)
        return;
    readTrigger(args.at(1).value<QDBusArgument>());
    Q_EMIT backendChanged();
}

bool GlobalShortcut::canConfigure() const
{
    return m_backend == Backend::Portal && m_portalVersion >= 2;
}

void GlobalShortcut::configure()
{
    if (!canConfigure())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(Portal::Service), QLatin1String(Portal::Path), QLatin1String(Iface),
                                                      QStringLiteral("ConfigureShortcuts"));
    msg.setArguments({QVariant::fromValue(QDBusObjectPath(m_session)), QString(), QVariantMap()});
    QDBusConnection::sessionBus().asyncCall(msg);
}

void GlobalShortcut::startKGlobalAccel()
{
    auto *iface = QDBusConnection::sessionBus().interface();
    if (!iface || !iface->isServiceRegistered(QStringLiteral("org.kde.kglobalaccel"))) {
        // kglobalaccel is D-Bus activatable on Plasma; elsewhere it is simply missing.
        const QStringList activatable = iface ? iface->activatableServiceNames().value() : QStringList();
        if (!activatable.contains(QStringLiteral("org.kde.kglobalaccel"))) {
            setBackend(Backend::Unavailable);
            return;
        }
    }
    m_action = new QAction(tr("Show or hide Remindr"), this);
    m_action->setObjectName(QLatin1String(ShortcutId));
    m_action->setProperty("componentName", QLatin1String(AppId));
    m_action->setProperty("componentDisplayName", QStringLiteral("Remindr"));
    const QKeySequence seq(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_R);
    if (!KGlobalAccel::self()->setGlobalShortcut(m_action, seq)) {
        setBackend(Backend::Unavailable);
        return;
    }
    connect(m_action, &QAction::triggered, this, &GlobalShortcut::activated);
    const auto active = KGlobalAccel::self()->shortcut(m_action);
    m_trigger = active.isEmpty() ? QString() : active.first().toString(QKeySequence::NativeText);
    connect(KGlobalAccel::self(), &KGlobalAccel::globalShortcutChanged, this, [this](QAction *a, const QKeySequence &seq) {
        if (a == m_action) {
            m_trigger = seq.toString(QKeySequence::NativeText);
            Q_EMIT backendChanged();
        }
    });
    setBackend(Backend::KGlobalAccel);
}

} // namespace Remindr
