// SPDX-License-Identifier: MIT
#pragma once

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

class QAction;

namespace Remindr {

// Ctrl+Alt+Shift+R toggle. Tries the GlobalShortcuts portal, then KGlobalAccel, else reports Unavailable.
class GlobalShortcut : public QObject
{
    Q_OBJECT
public:
    enum class Backend { Pending, Portal, KGlobalAccel, Unavailable };

    explicit GlobalShortcut(QObject *parent = nullptr);
    void start();
    Backend backend() const { return m_backend; }
    QString triggerDescription() const { return m_trigger; }
    QString statusText() const;
    // Portal v2+: asks the portal to show its own shortcut configuration UI.
    bool canConfigure() const;
    void configure();

    static constexpr auto ShortcutId = "toggle-window";
    static constexpr auto DefaultTrigger = "CTRL+ALT+SHIFT+r";

Q_SIGNALS:
    void activated();
    void backendChanged();

private Q_SLOTS:
    void onPortalActivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
    void onPortalShortcutsChanged(const QDBusMessage &msg);

private:
    void startPortal();
    void bindPortal();
    void startKGlobalAccel();
    void setBackend(Backend b);
    void readTrigger(const QDBusArgument &arg);

    Backend m_backend = Backend::Pending;
    QString m_session;
    QString m_trigger;
    uint m_portalVersion = 0;
    QAction *m_action = nullptr;
};

} // namespace Remindr
