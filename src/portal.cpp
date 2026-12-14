// SPDX-License-Identifier: MIT
#include "portal.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QRandomGenerator>
#include <QTimer>

namespace Remindr::Portal {

namespace {

class ResponseReceiver : public QObject
{
    Q_OBJECT
public:
    ResponseReceiver(const QString &path, QObject *context, ResponseFn cb, int timeoutMs)
        : QObject(context)
        , m_path(path)
        , m_cb(std::move(cb))
    {
        QDBusConnection::sessionBus().connect(QLatin1String(Service), m_path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"), this,
                                              SLOT(onResponse(uint, QVariantMap)));
        QTimer::singleShot(timeoutMs, this, [this] {
            finish(2, {});
        });
    }

    void finish(uint code, const QVariantMap &results)
    {
        if (m_done)
            return;
        m_done = true;
        QDBusConnection::sessionBus().disconnect(QLatin1String(Service), m_path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                                                 this, SLOT(onResponse(uint, QVariantMap)));
        if (m_cb)
            m_cb(code, results);
        deleteLater();
    }

public Q_SLOTS:
    void onResponse(uint code, const QVariantMap &results)
    {
        finish(code, results);
    }

private:
    QString m_path;
    ResponseFn m_cb;
    bool m_done = false;
};

} // namespace

QString newToken()
{
    return QStringLiteral("remindr%1").arg(QRandomGenerator::global()->generate());
}

void request(const QString &interface, const QString &method, QVariantList args, QObject *context, ResponseFn cb, int timeoutMs)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString token = newToken();
    QVariantMap options = args.isEmpty() ? QVariantMap() : args.takeLast().toMap();
    options.insert(QStringLiteral("handle_token"), token);
    args.append(options);

    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    // Subscribe before calling so a fast Response can't be missed.
    auto *receiver = new ResponseReceiver(path, context, std::move(cb), timeoutMs);

    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path), interface, method);
    msg.setArguments(args);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), receiver);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, receiver, [receiver](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            qWarning("remindr: portal call failed: %s", qPrintable(w->error().message()));
            receiver->finish(2, {});
        }
    });
}

uint interfaceVersion(const QString &interface)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path), QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    msg.setArguments({interface, QStringLiteral("version")});
    const QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return 0;
    return reply.arguments().first().value<QDBusVariant>().variant().toUInt();
}

void registerHostApp(const QString &appId)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path), QStringLiteral("org.freedesktop.host.portal.Registry"),
                                                      QStringLiteral("Register"));
    msg.setArguments({appId, QVariantMap()});
    QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
}

} // namespace Remindr::Portal

#include "portal.moc"
