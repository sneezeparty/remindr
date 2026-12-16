// SPDX-License-Identifier: MIT
#include "colormenu.h"
#include "taskstore.h"
#include "theme.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QToolButton>
#include <QWidgetAction>

namespace Remindr {

// A filled circle; the current color gets a ring around it.
static QIcon swatchIcon(const QColor &color, bool current, const QColor &ring, qreal dpr)
{
    const int size = 20;
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (current) {
        p.setPen(QPen(ring, 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(1, 1, size - 2, size - 2));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QRectF(4, 4, size - 8, size - 8));
    return QIcon(pm);
}

void addColorSection(QMenu *menu, const QString &current, std::function<void(const QString &)> request)
{
    auto pick = [menu, request](const QString &key) {
        menu->close();
        request(key);
    };
    auto *swatches = new QWidget(menu);
    auto *sl = new QHBoxLayout(swatches);
    sl->setContentsMargins(8, 4, 8, 4);
    sl->setSpacing(2);
    const QColor ring = menu->palette().color(QPalette::Text);
    for (const QString &key : taskColorKeys()) {
        auto *b = new QToolButton(swatches);
        b->setObjectName(QStringLiteral("swatch-") + key);
        b->setAutoRaise(true);
        b->setIconSize(QSize(20, 20));
        b->setIcon(swatchIcon(Theme::taskColor(key), key == current, ring, menu->devicePixelRatioF()));
        const QString name = Theme::taskColorName(key);
        b->setToolTip(name);
        b->setAccessibleName(key == current ? QCoreApplication::translate("Remindr::ColorMenu", "%1 (current color)").arg(name) : name);
        b->setFocusPolicy(Qt::StrongFocus);
        QObject::connect(b, &QToolButton::clicked, menu, [pick, key] {
            pick(key);
        });
        sl->addWidget(b);
    }
    auto *swatchAction = new QWidgetAction(menu);
    swatchAction->setDefaultWidget(swatches);
    menu->addSection(QCoreApplication::translate("Remindr::ColorMenu", "Color"));
    menu->addAction(swatchAction);
    QAction *none = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-clear")), QCoreApplication::translate("Remindr::ColorMenu", "No Color"), menu, [pick] {
        pick(QString());
    });
    none->setObjectName(QStringLiteral("swatch-none"));
    none->setEnabled(!current.isEmpty());
}

} // namespace Remindr
