// SPDX-License-Identifier: MIT
#pragma once

#include <QIcon>
#include <QString>

namespace Remindr::AppInfo {

struct Info {
    QString id;   // what we store and match on (desktop file name, else resource class)
    QString name; // human-readable
    QIcon icon;
};

// Looks up <id>.desktop in the XDG application dirs for a friendly name/icon. Falls back to a prettified id.
Info lookup(const QString &id);

} // namespace Remindr::AppInfo
