// SPDX-License-Identifier: MIT
#include "theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QHash>
#include <QPalette>
#include <QStyleHints>

namespace Remindr::Theme {

static Appearance s_mode = Appearance::System;
static bool s_hooked = false;

// Breeze Light / Breeze Dark (Plasma 6) key colours.
static QPalette breeze(bool dark)
{
    const QColor window = dark ? QColor(0x20, 0x23, 0x26) : QColor(0xef, 0xf0, 0xf1);
    const QColor view = dark ? QColor(0x14, 0x16, 0x18) : QColor(0xff, 0xff, 0xff);
    const QColor button = dark ? QColor(0x29, 0x2c, 0x30) : QColor(0xfc, 0xfc, 0xfc);
    const QColor text = dark ? QColor(0xfc, 0xfc, 0xfc) : QColor(0x23, 0x26, 0x29);
    const QColor disabled = dark ? QColor(0xa1, 0xa9, 0xb1) : QColor(0x70, 0x7d, 0x8a);
    const QColor highlight(0x3d, 0xae, 0xe9);
    QPalette p;
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, view);
    p.setColor(QPalette::AlternateBase, dark ? QColor(0x1d, 0x1f, 0x22) : QColor(0xf7, 0xf7, 0xf7));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, highlight);
    p.setColor(QPalette::HighlightedText, QColor(0xfc, 0xfc, 0xfc));
    p.setColor(QPalette::ToolTipBase, window);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, disabled);
    p.setColor(QPalette::Link, QColor(0x1d, 0x99, 0xf3));
    p.setColor(QPalette::Light, dark ? QColor(0x40, 0x45, 0x4b) : Qt::white);
    p.setColor(QPalette::Midlight, dark ? QColor(0x33, 0x37, 0x3c) : QColor(0xf7, 0xf7, 0xf7));
    p.setColor(QPalette::Mid, dark ? QColor(0x26, 0x29, 0x2c) : QColor(0xd1, 0xd5, 0xd9));
    p.setColor(QPalette::Dark, dark ? QColor(0x14, 0x16, 0x18) : QColor(0x88, 0x8e, 0x93));
    p.setColor(QPalette::Shadow, Qt::black);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, disabled);
    return p;
}

static bool desktopIsKde()
{
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive);
}

static bool systemPrefersDark()
{
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown)
        return scheme == Qt::ColorScheme::Dark;
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
}

static void applyNow()
{
    if (s_mode == Appearance::System) {
        QGuiApplication::styleHints()->unsetColorScheme();
        if (desktopIsKde()) {
            // KDE's platform theme provides the user's actual color scheme and updates it live.
            QApplication::setPalette(QPalette());
        } else {
            QApplication::setPalette(breeze(systemPrefersDark()));
        }
        return;
    }
    const bool dark = s_mode == Appearance::Dark;
    QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    QApplication::setPalette(breeze(dark));
}

void apply(Appearance a)
{
    s_mode = a;
    if (!s_hooked) {
        s_hooked = true;
        // freedesktop color-scheme portal (org.freedesktop.appearance) changes arrive here.
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, [] {
            if (s_mode == Appearance::System && !desktopIsKde())
                applyNow();
        });
    }
    applyNow();
}

bool isDark()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

QColor taskColor(const QString &key)
{
    // Breeze-family hues; slightly deeper on light backgrounds so the stripe and swatch stay visible.
    struct Shade { const char *key; QRgb light; QRgb dark; };
    static const Shade shades[] = {
        {"red", 0xd83b4b, 0xed5565},    {"orange", 0xe06c00, 0xf67400}, {"yellow", 0xd4a017, 0xfdbc4b},
        {"green", 0x23a356, 0x2ecc71},  {"teal", 0x16a08a, 0x1abc9c},   {"blue", 0x2980b9, 0x3daee9},
        {"purple", 0x8e44ad, 0xa66dd4}, {"pink", 0xd63384, 0xf06eaa},
    };
    for (const Shade &s : shades) {
        if (key == QLatin1String(s.key))
            return QColor::fromRgb(isDark() ? s.dark : s.light);
    }
    return {};
}

QString taskColorName(const QString &key)
{
    static const QHash<QString, const char *> names = {
        {QStringLiteral("red"), QT_TRANSLATE_NOOP("Remindr::Theme", "Red")},
        {QStringLiteral("orange"), QT_TRANSLATE_NOOP("Remindr::Theme", "Orange")},
        {QStringLiteral("yellow"), QT_TRANSLATE_NOOP("Remindr::Theme", "Yellow")},
        {QStringLiteral("green"), QT_TRANSLATE_NOOP("Remindr::Theme", "Green")},
        {QStringLiteral("teal"), QT_TRANSLATE_NOOP("Remindr::Theme", "Teal")},
        {QStringLiteral("blue"), QT_TRANSLATE_NOOP("Remindr::Theme", "Blue")},
        {QStringLiteral("purple"), QT_TRANSLATE_NOOP("Remindr::Theme", "Purple")},
        {QStringLiteral("pink"), QT_TRANSLATE_NOOP("Remindr::Theme", "Pink")},
    };
    const char *n = names.value(key);
    return n ? QCoreApplication::translate("Remindr::Theme", n) : QString();
}

QColor staleColor()
{
    return isDark() ? QColor(0xf6, 0x74, 0x00) : QColor(0xd3, 0x54, 0x00);
}

QColor mutedText()
{
    QColor c = QApplication::palette().color(QPalette::WindowText);
    c.setAlphaF(0.55);
    return c;
}

} // namespace Remindr::Theme
