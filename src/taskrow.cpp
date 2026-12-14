// SPDX-License-Identifier: MIT
#include "taskrow.h"
#include "theme.h"

#include <QCheckBox>
#include <QEnterEvent>
#include <QHBoxLayout>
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
    lay->addWidget(m_check, 0, Qt::AlignTop);

    m_text = new QLabel(this);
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

    connect(m_editBtn, &QToolButton::clicked, this, &TaskRow::startEdit);
    connect(m_pinBtn, &QToolButton::clicked, this, [this] {
        Q_EMIT pinToggleRequested(m_task.id);
    });
    connect(m_removeBtn, &QToolButton::clicked, this, [this] {
        Q_EMIT removeRequested(m_task.id);
    });
    updateButtons();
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

void TaskRow::changeEvent(QEvent *e)
{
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
    m_age->setToolTip(stale ? tr("Open for %n day(s). Still needed?", nullptr, days)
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
    if (m_hover || m_task.pinned) {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor c = palette().color(QPalette::Highlight);
        c.setAlphaF(m_hover ? 0.14 : 0.07);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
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
