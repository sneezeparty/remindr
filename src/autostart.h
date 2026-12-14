// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <functional>

namespace Remindr::Autostart {

// Native: writes/removes ~/.config/autostart/local.remindr.tasks.desktop.
// Flatpak: asks the XDG Background portal (RequestBackground with autostart).
// cb(ok, message) is called when done.
void set(bool enabled, QObject *context, std::function<void(bool ok, const QString &message)> cb);
bool isEnabledNative();
QString autostartFile();

} // namespace Remindr::Autostart
