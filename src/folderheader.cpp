// SPDX-License-Identifier: MIT
#include "folderheader.h"
#include "theme.h"
#include "colormenu.h"

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QTimer>
#include <QToolButton>

namespace Remindr {

FolderHeader::FolderHeader(const Folder &folder, int openCount, int staleCount, bool canMoveUp, bool canMoveDown, QWidget *parent)
    : QFrame(parent)
    , m_folder(folder)
    , m_canMoveUp(canMoveUp)
    , m_canMoveDown(canMoveDown)
{
    setObjectName(QStringLiteral("FolderHeader"));
    setProperty(FolderIdProperty, folder.id);
    setAttribute(Qt::WA_Hover);
    setFocusPolicy(Qt::TabFocus); // keyboard users Tab to it; a mouse click shouldn't leave a focus ring
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(tr("Folder “%1”, %2").arg(folder.name, folder.collapsed ? tr("collapsed") : tr("expanded")));
    setToolTip(folder.collapsed ? tr("Click to expand") : tr("Click to collapse"));

    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(4, 3, 2, 3);
    lay->setSpacing(4);

    m_arrow = new QLabel(this);
    m_arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    lay->addWidget(m_arrow, 0, Qt::AlignVCenter);

    m_name = new QLabel(folder.name, this);
    m_name->setObjectName(QStringLiteral("FolderName"));
    m_name->setTextFormat(Qt::PlainText);
    m_name->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    m_name->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    lay->addWidget(m_name, 0, Qt::AlignVCenter);

    m_editor = new QLineEdit(this);
    m_editor->setVisible(false);
    m_editor->setAccessibleName(tr("Folder name"));
    m_editor->installEventFilter(this);
    lay->addWidget(m_editor, 1, Qt::AlignVCenter);

    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("FolderCount"));
    m_count->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_count->setText(QString::number(openCount));
    QPalette p = m_count->palette();
    p.setColor(QPalette::WindowText, staleCount > 0 ? Theme::staleColor() : Theme::mutedText());
    m_count->setPalette(p);
    if (staleCount > 0) {
        QFont f = m_count->font();
        f.setBold(true);
        m_count->setFont(f);
        m_count->setToolTip(staleCount == 1 ? tr("1 task open for 3 days or more") : tr("%1 tasks open for 3 days or more").arg(staleCount));
    }
    lay->addWidget(m_count, 0, Qt::AlignVCenter);
    lay->addStretch(1);

    m_addBtn = new QToolButton(this);
    m_addBtn->setAutoRaise(true);
    m_addBtn->setIconSize(QSize(16, 16));
    m_addBtn->setToolTip(tr("Add a task to this folder"));
    m_addBtn->setAccessibleName(tr("Add a task to “%1”").arg(folder.name));
    m_addBtn->setFocusPolicy(Qt::TabFocus);
    m_addBtn->setCursor(Qt::ArrowCursor);
    QSizePolicy sp = m_addBtn->sizePolicy();
    sp.setRetainSizeWhenHidden(true);
    m_addBtn->setSizePolicy(sp);
    m_addBtn->setVisible(false);
    connect(m_addBtn, &QToolButton::clicked, this, [this] {
        emitLater([this] {
            Q_EMIT addHereRequested(m_folder.id);
        });
    });
    lay->addWidget(m_addBtn, 0, Qt::AlignVCenter);
    updateIcons();
}

// The header is rebuilt (deleted) when the store changes, so signals that change the store are sent from the
// event loop rather than from inside this widget's own event handlers.
void FolderHeader::emitLater(std::function<void()> f)
{
    QTimer::singleShot(0, this, std::move(f));
}

void FolderHeader::updateIcons()
{
    // A drawn chevron in the text color: points right (or left in RTL) when collapsed, down when expanded.
    const bool rtl = layoutDirection() == Qt::RightToLeft;
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(QSize(12, 12) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QColor c = palette().color(QPalette::WindowText);
        c.setAlphaF(0.75);
        p.setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPolygonF chevron;
        if (!m_folder.collapsed)
            chevron << QPointF(2.5, 4.5) << QPointF(6, 8) << QPointF(9.5, 4.5);
        else if (rtl)
            chevron << QPointF(7.5, 2.5) << QPointF(4, 6) << QPointF(7.5, 9.5);
        else
            chevron << QPointF(4.5, 2.5) << QPointF(8, 6) << QPointF(4.5, 9.5);
        p.drawPolyline(chevron);
    }
    m_arrow->setPixmap(pm);
    m_addBtn->setIcon(QIcon::fromTheme(QStringLiteral("list-add")));
}

void FolderHeader::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange)
        updateIcons();
    QFrame::changeEvent(e);
}

QMenu *FolderHeader::createContextMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    addColorSection(menu, m_folder.color, [this](const QString &color) {
        emitLater([this, color] {
            Q_EMIT colorRequested(m_folder.id, color);
        });
    });
    menu->addSeparator();
    menu->addAction(QIcon::fromTheme(QStringLiteral("list-add")), tr("Add Task Here"), this, [this] {
        emitLater([this] {
            Q_EMIT addHereRequested(m_folder.id);
        });
    });
    QAction *newFolder = menu->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder"), this, [this] {
        emitLater([this] {
            Q_EMIT newFolderRequested();
        });
    });
    newFolder->setObjectName(QStringLiteral("newFolder"));
    menu->addSeparator();
    menu->addAction(QIcon::fromTheme(QStringLiteral("edit-rename")), tr("Rename"), QKeySequence(Qt::Key_F2), this, &FolderHeader::startRename);
    menu->addSeparator();
    QAction *up = menu->addAction(QIcon::fromTheme(QStringLiteral("go-up")), tr("Move Up"), this, [this] {
        emitLater([this] {
            Q_EMIT moveRequested(m_folder.id, -1);
        });
    });
    up->setEnabled(m_canMoveUp);
    QAction *down = menu->addAction(QIcon::fromTheme(QStringLiteral("go-down")), tr("Move Down"), this, [this] {
        emitLater([this] {
            Q_EMIT moveRequested(m_folder.id, 1);
        });
    });
    down->setEnabled(m_canMoveDown);
    menu->addSeparator();
    QAction *del = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete Folder"), this, [this] {
        emitLater([this] {
            Q_EMIT deleteRequested(m_folder.id);
        });
    });
    del->setObjectName(QStringLiteral("deleteFolder"));
    del->setToolTip(tr("Its tasks move out of the folder. You can undo this."));
    menu->setToolTipsVisible(true);
    return menu;
}

void FolderHeader::contextMenuEvent(QContextMenuEvent *e)
{
    if (isRenaming())
        return;
    createContextMenu()->popup(e->globalPos());
    e->accept();
}

void FolderHeader::mousePressEvent(QMouseEvent *e)
{
    m_pressed = e->button() == Qt::LeftButton && !isRenaming();
    QFrame::mousePressEvent(e);
}

void FolderHeader::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_pressed && e->button() == Qt::LeftButton && rect().contains(e->position().toPoint())) {
        m_pressed = false;
        emitLater([this] {
            Q_EMIT toggleRequested(m_folder.id);
        });
        return;
    }
    m_pressed = false;
    QFrame::mouseReleaseEvent(e);
}

void FolderHeader::keyPressEvent(QKeyEvent *e)
{
    const bool rtl = layoutDirection() == Qt::RightToLeft;
    const int key = e->key();
    if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter
        || (key == (rtl ? Qt::Key_Right : Qt::Key_Left) && !m_folder.collapsed)
        || (key == (rtl ? Qt::Key_Left : Qt::Key_Right) && m_folder.collapsed)) {
        emitLater([this] {
            Q_EMIT toggleRequested(m_folder.id);
        });
        return;
    }
    if (key == Qt::Key_F2) {
        startRename();
        return;
    }
    QFrame::keyPressEvent(e);
}

void FolderHeader::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    m_addBtn->setVisible(!isRenaming());
    update();
    QFrame::enterEvent(e);
}

void FolderHeader::leaveEvent(QEvent *e)
{
    m_hover = false;
    m_addBtn->setVisible(m_addBtn->hasFocus());
    update();
    QFrame::leaveEvent(e);
}

void FolderHeader::setDropHighlight(bool on)
{
    if (m_dropHighlight == on)
        return;
    m_dropHighlight = on;
    update();
}

void FolderHeader::paintEvent(QPaintEvent *e)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    if (m_dropHighlight) {
        QColor fill = palette().color(QPalette::Highlight);
        fill.setAlphaF(0.30);
        p.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        p.setBrush(fill);
    } else {
        // A colored folder gets a tint of its color plus a stripe on the left, like a colored task.
        const QColor tag = Theme::taskColor(m_folder.color);
        QColor fill = tag.isValid() ? tag : palette().color(QPalette::WindowText);
        if (tag.isValid())
            fill.setAlphaF((Theme::isDark() ? 0.22 : 0.18) + (m_hover ? 0.08 : 0.0));
        else
            fill.setAlphaF(m_hover ? 0.10 : 0.05);
        p.setPen(hasFocus() ? QPen(palette().color(QPalette::Highlight), 1) : Qt::NoPen);
        p.setBrush(fill);
    }
    p.drawRoundedRect(r, 6, 6);
    if (const QColor tag = Theme::taskColor(m_folder.color); tag.isValid() && !m_dropHighlight) {
        p.setPen(Qt::NoPen);
        p.setBrush(tag);
        p.drawRoundedRect(QRectF(1.5, 4, 3, height() - 8), 1.5, 1.5);
    }
    QFrame::paintEvent(e);
}

bool FolderHeader::isRenaming() const
{
    return !m_editor->isHidden(); // also true for a header that was just created and isn't shown yet
}

void FolderHeader::startRename()
{
    if (isRenaming())
        return;
    m_editor->setText(m_folder.name);
    m_name->setVisible(false);
    m_count->setVisible(false);
    m_addBtn->setVisible(false);
    m_editor->setVisible(true);
    m_editor->selectAll();
    m_editor->setFocus();
    // A header made by the last rebuild is shown on the next event loop pass; focus it then too.
    QTimer::singleShot(0, m_editor, [e = m_editor] {
        e->setFocus();
        e->selectAll();
    });
}

void FolderHeader::finishRename(bool save)
{
    if (!isRenaming())
        return;
    const QString name = m_editor->text().simplified();
    m_editor->setVisible(false);
    m_name->setVisible(true);
    m_count->setVisible(true);
    if (save && !name.isEmpty() && name != m_folder.name) {
        m_folder.name = name;
        m_name->setText(name);
        emitLater([this, name] {
            Q_EMIT renameCommitted(m_folder.id, name);
        });
    }
}

bool FolderHeader::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_editor) {
        if (e->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(e);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                finishRename(true);
                setFocus();
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                finishRename(false);
                setFocus();
                return true;
            }
        } else if (e->type() == QEvent::FocusOut) {
            QTimer::singleShot(0, this, [this] {
                finishRename(true);
            });
        }
    }
    return QFrame::eventFilter(o, e);
}

} // namespace Remindr
