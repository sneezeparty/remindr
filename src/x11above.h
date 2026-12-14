// SPDX-License-Identifier: MIT
// X11 fallback for "stay on top" when KWin scripting isn't available: EWMH _NET_WM_STATE_ABOVE + _NET_ACTIVE_WINDOW.
#pragma once

#include "settings.h"

#include <QObject>
#include <QPointer>
#include <QWindow>
#include <functional>

namespace Remindr {

class X11Above : public QObject
{
    Q_OBJECT
public:
    explicit X11Above(QObject *parent = nullptr);
    static bool available(); // running on an X11 session

    void setWindow(QWindow *w) { m_window = w; }
    void setDecider(std::function<bool(const QString &appId)> fn) { m_decider = std::move(fn); }
    void apply(StayOnTop mode);
    QStringList runningApps() const; // WM_CLASS class names of other windows

private:
    void onActiveWindowChanged(WId wid);
    void setAbove(bool on);

    QPointer<QWindow> m_window;
    StayOnTop m_mode = StayOnTop::Never;
    std::function<bool(const QString &)> m_decider;
    bool m_connected = false;
};

} // namespace Remindr
