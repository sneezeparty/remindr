// SPDX-License-Identifier: MIT
#pragma once

#include "settings.h"

#include <QColor>
#include <QObject>

namespace Remindr::Theme {

// Applies System / Light / Dark. "System" keeps the platform palette (KDE color scheme, which updates live)
// and otherwise follows the freedesktop color-scheme portal setting via QStyleHints.
void apply(Appearance a);
bool isDark();
QColor staleColor();   // orange for tasks open >= 3 days
QColor mutedText();

} // namespace Remindr::Theme
