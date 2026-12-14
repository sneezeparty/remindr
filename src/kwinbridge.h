// SPDX-License-Identifier: MIT
// Loads/controls Remindr's KWin script over D-Bus (stay on top, screen-capture exclusion, position).
#pragma once

#include "settings.h"

#include <QObject>

namespace Remindr {

class KWinBridge : public QObject
{
    Q_OBJECT
public:
    explicit KWinBridge(QObject *parent = nullptr);
    ~KWinBridge() override;

    // True when running under KWin with its scripting D-Bus interface reachable.
    bool available() const { return m_available; }
    // True when this KWin supports Window.excludeFromCapture (Plasma 6.6+).
    bool supportsCaptureExclusion() const { return m_captureExclusion; }

    void apply(StayOnTop mode, bool excludeFromCapture, bool restorePosition);
    void reload(); // re-applies the last configuration (also refreshes the running-app list)
    void unload();

private:
    bool loadNow();
    QString scriptPath() const;
    void probe();

    bool m_available = false;
    bool m_captureExclusion = false;
    StayOnTop m_mode = StayOnTop::Never;
    bool m_exclude = false;
    bool m_restore = false;
    bool m_loaded = false;
    int m_generation = 0;
};

} // namespace Remindr
