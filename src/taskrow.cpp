// SPDX-License-Identifier: MIT
#include "taskrow.h"
#include "theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDrag>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QWidgetAction>
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QStackedWidget>
#include <QToolButton>
#include <QTimer>

namespace Remindr {

static QToolButton *iconButton(const QString &tooltip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setAutoRaise(true);
    b->setToolTip(tooltip);
    b->setAccessibleName(tooltip);
    b->setIconSize(QSize(16, 16));
    b->setFocusPolicy(Qt::TabFocus);
    QSizePolicy sp = b->sizePolicy();
    sp.setRetainSizeWhenHidden(true); // hover-only buttons must not reflow the text
    b->setSizePolicy(sp);
    return b;
}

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

TaskRow::TaskRow(const Task &task, QWidget *parent)
    : QFrame(parent)
    , m_task(task)
{
    setAttribute(Qt::WA_Hover);
    setObjectName(QStringLiteral("TaskRow"));

    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(6, 3, 2, 3);
    lay->setSpacing(4);

    m_check = new QCheckBox(this);
    m_check->setToolTip(tr("Mark as done"));
    m_check->setAccessibleName(tr("Mark “%1” as done").arg(task.text));
    connect(m_check, &QCheckBox::toggled, this, [this](bool on) {
        if (!on)
            return;
        // Let the tick render for a moment before the row goes away.
        QTimer::singleShot(150, this, [this] {
            Q_EMIT completeRequested(m_task.id);
        });
    });
    // The checkbox sits in a holder whose top margin lines it up with the first text line (see updateAlignment).
    m_checkHolder = new QWidget(this);
    auto *cl = new QVBoxLayout(m_checkHolder);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->addWidget(m_check);
    lay->addWidget(m_checkHolder, 0, Qt::AlignTop);

    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("TaskText"));
    m_text->setTextFormat(Qt::PlainText);
    m_text->setText(task.text);
    m_text->setWordWrap(true);
    m_text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy textPolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    textPolicy.setHeightForWidth(true); // keep word-wrap height-for-width, or rows size for the narrowest width
    m_text->setSizePolicy(textPolicy);
    m_text->setMinimumWidth(40);
    m_text->setToolTip(tr("Double-click to edit"));
    m_text->installEventFilter(this);
    lay->addWidget(m_text, 1);

    m_editor = new QLineEdit(this);
    m_editor->setVisible(false);
    m_editor->installEventFilter(this);
    m_editor->setAccessibleName(tr("Edit task"));
    lay->addWidget(m_editor, 1, Qt::AlignTop);

    // Right side: the age label, swapped for the action buttons while hovered, so the text never reflows.
    m_right = new QStackedWidget(this);
    m_right->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    auto *info = new QWidget(m_right);
    auto *il = new QHBoxLayout(info);
    il->setContentsMargins(0, 0, 4, 0);
    il->setSpacing(4);
    il->addStretch(1);
    m_pinMark = new QLabel(info);
    m_pinMark->setToolTip(tr("Pinned"));
    il->addWidget(m_pinMark, 0, Qt::AlignVCenter);
    m_age = new QLabel(info);
    m_age->setObjectName(QStringLiteral("TaskAge"));
    m_age->setTextFormat(Qt::PlainText);
    QFont small = m_age->font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    m_age->setFont(small);
    il->addWidget(m_age, 0, Qt::AlignVCenter);
    m_right->addWidget(info);

    auto *actions = new QWidget(m_right);
    auto *al = new QHBoxLayout(actions);
    al->setContentsMargins(0, 0, 0, 0);
    al->setSpacing(0);
    al->addStretch(1);
    m_editBtn = iconButton(tr("Edit"), actions);
    m_pinBtn = iconButton(task.pinned ? tr("Unpin") : tr("Pin to top"), actions);
    m_removeBtn = iconButton(tr("Remove (no longer needed)"), actions);
    m_pinBtn->setCheckable(true);
    m_pinBtn->setChecked(task.pinned);
    for (auto *b : {m_editBtn, m_pinBtn, m_removeBtn})
        al->addWidget(b);
    m_right->addWidget(actions);
    lay->addWidget(m_right, 0, Qt::AlignTop);
    updateIcons();
    updateAlignment();

    connect(m_editBtn, &QToolButton::clicked, this, &TaskRow::startEdit);
    connect(m_pinBtn, &QToolButton::clicked, this, [this] {
        Q_EMIT pinToggleRequested(m_task.id);
    });
    connect(m_removeBtn, &QToolButton::clicked, this, [this] {
        Q_EMIT removeRequested(m_task.id);
    });
    updateButtons();
}

QMenu *TaskRow::createContextMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    // Emit after the menu has closed: the change rebuilds the list, which deletes this row.
    auto request = [this, menu](const QString &color) {
        menu->close();
        QTimer::singleShot(0, this, [this, color] {
            Q_EMIT colorRequested(m_task.id, color);
        });
    };

    auto *swatches = new QWidget(menu);
    auto *sl = new QHBoxLayout(swatches);
    sl->setContentsMargins(8, 4, 8, 4);
    sl->setSpacing(2);
    const QColor ring = palette().color(QPalette::Text);
    for (const QString &key : taskColorKeys()) {
        auto *b = new QToolButton(swatches);
        b->setObjectName(QStringLiteral("swatch-") + key);
        b->setAutoRaise(true);
        b->setIconSize(QSize(20, 20));
        b->setIcon(swatchIcon(Theme::taskColor(key), key == m_task.color, ring, devicePixelRatioF()));
        const QString name = Theme::taskColorName(key);
        b->setToolTip(name);
        b->setAccessibleName(key == m_task.color ? tr("%1 (current color)").arg(name) : name);
        b->setFocusPolicy(Qt::StrongFocus);
        connect(b, &QToolButton::clicked, this, [request, key] {
            request(key);
        });
        sl->addWidget(b);
    }
    auto *swatchAction = new QWidgetAction(menu);
    swatchAction->setDefaultWidget(swatches);
    menu->addSection(tr("Color"));
    menu->addAction(swatchAction);
    QAction *none = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-clear")), tr("No Color"), this, [request] {
        request(QString());
    });
    none->setObjectName(QStringLiteral("swatch-none"));
    none->setEnabled(!m_task.color.isEmpty());

    menu->addSeparator();
    QMenu *move = menu->addMenu(QIcon::fromTheme(QStringLiteral("folder")), tr("Move to Folder"));
    move->setObjectName(QStringLiteral("moveToFolder"));
    auto later = [this](std::function<void()> f) {
        QTimer::singleShot(0, this, std::move(f));
    };
    for (const Folder &f : std::as_const(m_folderChoices)) {
        QAction *a = move->addAction(QIcon::fromTheme(QStringLiteral("folder")), f.name, this, [this, later, id = f.id] {
            later([this, id] {
                Q_EMIT folderRequested(m_task.id, id);
            });
        });
        a->setCheckable(true);
        a->setChecked(f.id == m_task.folderId);
        a->setEnabled(f.id != m_task.folderId);
    }
    if (!m_task.folderId.isEmpty()) {
        move->addSeparator();
        move->addAction(QIcon::fromTheme(QStringLiteral("go-up")), tr("Out of Folder"), this, [this, later] {
            later([this] {
                Q_EMIT folderRequested(m_task.id, QString());
            });
        });
    }
    if (!move->isEmpty())
        move->addSeparator();
    move->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder…"), this, [this, later] {
        later([this] {
            Q_EMIT newFolderRequested(m_task.id);
        });
    });
    menu->addAction(m_editBtn->icon(), tr("Edit"), this, &TaskRow::startEdit);
    menu->addAction(m_pinBtn->icon(), m_task.pinned ? tr("Unpin") : tr("Pin to Top"), this, [this] {
        QTimer::singleShot(0, this, [this] {
            Q_EMIT pinToggleRequested(m_task.id);
        });
    });
    menu->addAction(m_removeBtn->icon(), tr("Remove"), this, [this] {
        QTimer::singleShot(0, this, [this] {
            Q_EMIT removeRequested(m_task.id);
        });
    });
    menu->addSeparator();
    QAction *newTask = menu->addAction(QIcon::fromTheme(QStringLiteral("list-add")), tr("New Task"), this, [this, later] {
        later([this] {
            Q_EMIT newTaskRequested(m_task.folderId);
        });
    });
    newTask->setObjectName(QStringLiteral("newTask"));
    QAction *newFolder = menu->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder"), this, [this, later] {
        later([this] {
            Q_EMIT newFolderRequested(QString());
        });
    });
    newFolder->setObjectName(QStringLiteral("newFolder"));
    return menu;
}

void TaskRow::mousePressEvent(QMouseEvent *e)
{
    m_dragArmed = e->button() == Qt::LeftButton && !isEditing();
    m_pressPos = e->position().toPoint();
    QFrame::mousePressEvent(e);
}

// Drag a task onto a folder (or out of one) to move it.
void TaskRow::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragArmed || !(e->buttons() & Qt::LeftButton)
        || (e->position().toPoint() - m_pressPos).manhattanLength() < QApplication::startDragDistance()) {
        QFrame::mouseMoveEvent(e);
        return;
    }
    m_dragArmed = false;
    auto *mime = new QMimeData;
    mime->setData(QString::fromLatin1(DragMimeType), m_task.id.toUtf8());
    mime->setText(m_task.text);
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    const bool hover = m_hover;
    m_hover = false;
    m_right->setCurrentIndex(0);
    QPixmap pm = grab();
    m_hover = hover;
    QPixmap faded(pm.size());
    faded.setDevicePixelRatio(pm.devicePixelRatio());
    faded.fill(Qt::transparent);
    {
        QPainter p(&faded);
        p.setOpacity(0.8);
        p.drawPixmap(0, 0, pm);
    }
    drag->setPixmap(faded);
    drag->setHotSpot(m_pressPos);
    drag->exec(Qt::MoveAction); // the drop target updates the store
}

void TaskRow::contextMenuEvent(QContextMenuEvent *e)
{
    if (isEditing())
        return; // the line edit has its own menu
    createContextMenu()->popup(e->globalPos());
    e->accept();
}

void TaskRow::updateIcons()
{
    m_editBtn->setIcon(QIcon::fromTheme(QStringLiteral("document-edit"), QIcon::fromTheme(QStringLiteral("edit-rename"))));
    m_pinBtn->setIcon(QIcon::fromTheme(m_task.pinned ? QStringLiteral("window-unpin") : QStringLiteral("window-pin"),
                                       QIcon::fromTheme(QStringLiteral("pin"))));
    m_removeBtn->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete-remove"), QIcon::fromTheme(QStringLiteral("window-close"))));
    m_pinMark->setPixmap(QIcon::fromTheme(QStringLiteral("window-pin"), QIcon::fromTheme(QStringLiteral("pin"))).pixmap(QSize(12, 12), devicePixelRatioF()));
    m_pinMark->setVisible(m_task.pinned);
}

// The right side is as tall as the hover buttons, and the age label is centered in it. Pad the checkbox and the
// text so the first line of the task is centered on the same line, and a one-line row is evenly spaced.
void TaskRow::updateAlignment()
{
    const int lineH = m_right->sizeHint().height();
    const int textPad = qMax(0, (lineH - m_text->fontMetrics().height()) / 2);
    m_text->setContentsMargins(0, textPad, 0, textPad);
    const int checkPad = qMax(0, (lineH - m_check->sizeHint().height()) / 2);
    m_checkHolder->layout()->setContentsMargins(0, checkPad, 0, 0);
    // The editor replaces the text while editing; center it on the same line.
    const int editPad = qMax(0, (lineH - m_editor->sizeHint().height()) / 2);
    static_cast<QBoxLayout *>(layout())->setAlignment(m_editor, editPad > 0 ? Qt::AlignVCenter : Qt::AlignTop);
}

void TaskRow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange)
        updateAlignment();
    if (e->type() == QEvent::PaletteChange)
        updateIcons();
    QFrame::changeEvent(e);
}

void TaskRow::updateAge(const QDateTime &now, AgeDisplay mode)
{
    m_age->setText(ageLabel(m_task.createdAt, now, mode));
    const bool stale = isStale(m_task.createdAt, now);
    QPalette p = m_age->palette();
    p.setColor(QPalette::WindowText, stale ? Theme::staleColor() : Theme::mutedText());
    m_age->setPalette(p);
    QFont f = m_age->font();
    f.setBold(stale);
    m_age->setFont(f);
    const int days = ageInDays(m_task.createdAt, now);
    m_age->setToolTip(stale ? tr("Open for %1 days. Still needed?").arg(days)
                            : tr("Added %1").arg(QLocale().toString(m_task.createdAt.toLocalTime(), QLocale::LongFormat)));
}

void TaskRow::updateButtons()
{
    const bool actions = (m_hover || m_editBtn->hasFocus() || m_pinBtn->hasFocus() || m_removeBtn->hasFocus()) && !isEditing();
    m_right->setCurrentIndex(actions ? 1 : 0);
}

void TaskRow::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    updateButtons();
    update();
    QFrame::enterEvent(e);
}

void TaskRow::leaveEvent(QEvent *e)
{
    m_hover = false;
    updateButtons();
    update();
    QFrame::leaveEvent(e);
}

void TaskRow::paintEvent(QPaintEvent *e)
{
    const QColor tag = Theme::taskColor(m_task.color);
    if (m_hover || m_task.pinned || tag.isValid()) {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        // Colored tasks get a tint of their color plus a stripe on the left; others the usual highlight.
        QColor c = tag.isValid() ? tag : palette().color(QPalette::Highlight);
        if (tag.isValid())
            c.setAlphaF((Theme::isDark() ? 0.16 : 0.13) + (m_hover ? 0.08 : 0.0));
        else
            c.setAlphaF(m_hover ? 0.14 : 0.07);
        p.setBrush(c);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
        if (tag.isValid()) {
            p.setBrush(tag);
            p.drawRoundedRect(QRectF(1.5, 4, 3, height() - 8), 1.5, 1.5);
        }
    }
    QFrame::paintEvent(e);
}

bool TaskRow::isEditing() const
{
    return m_editor->isVisible();
}

void TaskRow::startEdit()
{
    if (isEditing())
        return;
    m_editor->setText(m_task.text);
    m_text->setVisible(false);
    m_editor->setVisible(true);
    m_editor->setFocus();
    m_editor->selectAll();
    updateButtons();
}

void TaskRow::finishEdit(bool save)
{
    if (!isEditing())
        return;
    const QString text = m_editor->text().simplified();
    m_editor->setVisible(false);
    m_text->setVisible(true);
    updateButtons();
    if (save && !text.isEmpty() && text != m_task.text) {
        m_task.text = text;
        m_text->setText(text);
        Q_EMIT editCommitted(m_task.id, text);
    }
}

bool TaskRow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_text && e->type() == QEvent::MouseButtonDblClick) {
        startEdit();
        return true;
    }
    if (o == m_editor) {
        if (e->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(e);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                finishEdit(true);
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                finishEdit(false);
                return true;
            }
        } else if (e->type() == QEvent::FocusOut) {
            // Clicking elsewhere keeps the edit, like most inline editors.
            QTimer::singleShot(0, this, [this] {
                finishEdit(true);
            });
        }
    }
    return QFrame::eventFilter(o, e);
}

} // namespace Remindr
