// SPDX-License-Identifier: MIT
#include "x11above.h"

#include <KWindowInfo>
#include <KWindowSystem>
#include <KX11Extras>
#include <netwm_def.h>

#include <QGuiApplication>

namespace Remindr {

X11Above::X11Above(QObject *parent)
    : QObject(parent)
{
}

bool X11Above::available()
{
    return KWindowSystem::isPlatformX11();
}

static QString classOf(WId wid)
{
    // Only WM_CLASS is requested; window titles are never read.
    KWindowInfo info(wid, NET::Properties(), NET::WM2WindowClass);
    return info.valid() ? QString::fromUtf8(info.windowClassClass()) : QString();
}

void X11Above::apply(StayOnTop mode)
{
    if (!available() || !m_window)
        return;
    m_mode = mode;
    if (mode == StayOnTop::ChosenApps && !m_connected) {
        connect(KX11Extras::self(), &KX11Extras::activeWindowChanged, this, &X11Above::onActiveWindowChanged);
        m_connected = true;
    }
    switch (mode) {
    case StayOnTop::AboveAll:
        setAbove(true);
        break;
    case StayOnTop::Never:
        setAbove(false);
        break;
    case StayOnTop::ChosenApps:
        onActiveWindowChanged(KX11Extras::activeWindow());
        break;
    }
}

void X11Above::onActiveWindowChanged(WId wid)
{
    if (m_mode != StayOnTop::ChosenApps || !m_window || !wid || wid == m_window->winId())
        return;
    const QString cls = classOf(wid);
    if (cls.compare(QLatin1String(AppId), Qt::CaseInsensitive) == 0)
        return;
    setAbove(m_decider && m_decider(cls));
}

void X11Above::setAbove(bool on)
{
    if (!m_window || !m_window->isVisible())
        return;
    if (on)
        KX11Extras::setState(m_window->winId(), NET::KeepAbove);
    else
        KX11Extras::clearState(m_window->winId(), NET::KeepAbove);
}

QStringList X11Above::runningApps() const
{
    QStringList out;
    if (!available())
        return out;
    const auto windows = KX11Extras::windows();
    for (WId wid : windows) {
        KWindowInfo info(wid, NET::WMWindowType, NET::WM2WindowClass);
        if (!info.valid() || info.windowType(NET::NormalMask) != NET::Normal)
            continue;
        const QString cls = QString::fromUtf8(info.windowClassClass());
        if (!cls.isEmpty() && cls.compare(QLatin1String(AppId), Qt::CaseInsensitive) != 0 && !out.contains(cls))
            out.append(cls);
    }
    return out;
}

} // namespace Remindr
