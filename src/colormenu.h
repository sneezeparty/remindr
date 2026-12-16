// SPDX-License-Identifier: MIT
#pragma once

#include <QString>

#include <functional>

class QMenu;

namespace Remindr {

// Adds a "Color" section to a context menu: the 8 swatches (objectName "swatch-<key>") and
// "No Color" ("swatch-none"). request(key) is called with "" for No Color; the menu closes first.
void addColorSection(QMenu *menu, const QString &current, std::function<void(const QString &)> request);

} // namespace Remindr
