// SPDX-License-Identifier: MIT
// Minimal helper for xdg-desktop-portal's Request/Response pattern.
#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>
#include <functional>

namespace Remindr::Portal {

inline constexpr auto Service = "org.freedesktop.portal.Desktop";
inline constexpr auto Path = "/org/freedesktop/portal/desktop";

using ResponseFn = std::function<void(uint response, const QVariantMap &results)>;

// Calls interface.method(args..., options) where options is the last arg (a QVariantMap).
// A handle_token is added to options and the matching Response signal is delivered to cb.
// response: 0 = success, 1 = cancelled by user, 2 = other error / timeout / D-Bus error.
void request(const QString &interface, const QString &method, QVariantList args, QObject *context, ResponseFn cb, int timeoutMs = 60000);

// The portal's version for an interface, or 0 if the portal/interface is unavailable.
uint interfaceVersion(const QString &interface);

// For non-sandboxed apps: tell the portal our app ID (xdg-desktop-portal >= 1.19). Harmless if unsupported.
void registerHostApp(const QString &appId);

QString newToken();

} // namespace Remindr::Portal
