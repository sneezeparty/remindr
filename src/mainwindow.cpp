// SPDX-License-Identifier: MIT
#include "mainwindow.h"
#include "app.h"
#include "settings.h"
#include "taskrow.h"
#include "theme.h"

#include <KWindowEffects>

#include <QApplication>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace Remindr {

MainWindow::MainWindow(App *app)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)
    , m_app(app)
{
    setWindowTitle(QStringLiteral("Remindr"));
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setMinimumSize(240, 180);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(ResizeMargin + 4, ResizeMargin, ResizeMargin + 4, ResizeMargin + 4);
    root->setSpacing(6);

    // Top bar: drag to move.
    m_titleBar = new QWidget(this);
    m_titleBar->installEventFilter(this);
    m_titleBar->setCursor(Qt::OpenHandCursor);
    auto *tb = new QHBoxLayout(m_titleBar);
    tb->setContentsMargins(4, 2, 0, 0);
    tb->setSpacing(2);
    m_title = new QLabel(QStringLiteral("Remindr"), m_titleBar);
    QFont tf = m_title->font();
    tf.setBold(true);
    m_title->setFont(tf);
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_count = new QLabel(m_titleBar);
    m_count->setAttribute(Qt::WA_TransparentForMouseEvents);
    tb->addWidget(m_title);
    tb->addWidget(m_count);
    tb->addStretch(1);

    m_menuBtn = new QToolButton(m_titleBar);
    m_menuBtn->setAutoRaise(true);
    m_menuBtn->setToolTip(tr("Menu"));
    m_menuBtn->setAccessibleName(tr("Menu"));
    m_menuBtn->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(m_menuBtn);
    menu->addAction(QIcon::fromTheme(QStringLiteral("configure")), tr("Settings…"), QKeySequence(Qt::CTRL | Qt::Key_Comma), app, &App::openSettings);
    menu->addAction(QIcon::fromTheme(QStringLiteral("folder-open")), tr("Open Saved Files Folder"), app, &App::openExportFolder);
    menu->addSeparator();
    menu->addAction(QIcon::fromTheme(QStringLiteral("edit-undo")), tr("Undo"), QKeySequence::Undo, app, &App::undo);
    menu->addAction(QIcon::fromTheme(QStringLiteral("view-hidden")), tr("Hide Window"), app, &App::hideWindow);
    menu->addSeparator();
    menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), tr("Quit Remindr"), QKeySequence(Qt::CTRL | Qt::Key_Q), app, &App::quit);
    m_menuBtn->setMenu(menu);
    m_menuBtn->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));

    m_closeBtn = new QToolButton(m_titleBar);
    m_closeBtn->setAutoRaise(true);
    m_closeBtn->setAccessibleName(tr("Close"));
    connect(m_closeBtn, &QToolButton::clicked, this, &QWidget::close);
    tb->addWidget(m_menuBtn);
    tb->addWidget(m_closeBtn);
    root->addWidget(m_titleBar);

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Add a task and press Enter"));
    m_input->setClearButtonEnabled(true);
    m_input->setAccessibleName(tr("New task"));
    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        m_app->store()->add(m_input->text()); // blank input is ignored by the store
        m_input->clear();
    });
    root->addWidget(m_input);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_list = new QWidget;
    m_list->setAutoFillBackground(false);
    m_listLayout = new QVBoxLayout(m_list);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(1);
    m_empty = new QLabel(tr("Nothing to do. Add a task above."), m_list);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_listLayout->addWidget(m_empty);
    m_listLayout->addStretch(1);
    m_scroll->setWidget(m_list);
    root->addWidget(m_scroll, 1);

    // Undo bar
    m_undoBar = new QFrame(this);
    m_undoBar->setObjectName(QStringLiteral("UndoBar"));
    auto *ub = new QHBoxLayout(m_undoBar);
    ub->setContentsMargins(8, 2, 2, 2);
    m_undoLabel = new QLabel(m_undoBar);
    m_undoLabel->setTextFormat(Qt::PlainText);
    m_undoBtn = new QPushButton(tr("Undo"), m_undoBar);
    m_undoBtn->setToolTip(tr("Undo (Ctrl+Z)"));
    m_undoBtn->setFlat(true);
    connect(m_undoBtn, &QPushButton::clicked, app, &App::undo);
    ub->addWidget(m_undoLabel, 1);
    ub->addWidget(m_undoBtn);
    m_undoBar->setVisible(false);
    root->addWidget(m_undoBar);
    m_undoTimer.setSingleShot(true);
    m_undoTimer.setInterval(6000);
    connect(&m_undoTimer, &QTimer::timeout, this, &MainWindow::hideUndo);

    // Ctrl+Z, Ctrl+Q and Ctrl+, come from the menu actions above (Qt activates menu shortcuts for the window).
    // Defining them again as QShortcuts would make them ambiguous and neither would fire.
    auto *find = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_N), this);
    connect(find, &QShortcut::activated, this, &MainWindow::focusInput);

    m_ageTimer.setInterval(60 * 1000);
    connect(&m_ageTimer, &QTimer::timeout, this, &MainWindow::refreshAges);
    m_ageTimer.start();

    m_saveGeometryTimer.setSingleShot(true);
    m_saveGeometryTimer.setInterval(500);
    connect(&m_saveGeometryTimer, &QTimer::timeout, app, [this] {
        m_app->rememberGeometry(size(), isWayland() ? std::optional<QPoint>() : std::optional<QPoint>(pos()));
    });

    updateIcons();
    rebuild();
}

void MainWindow::updateIcons()
{
    m_menuBtn->setIcon(QIcon::fromTheme(QStringLiteral("application-menu"), QIcon::fromTheme(QStringLiteral("open-menu-symbolic"))));
    m_closeBtn->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    m_closeBtn->setToolTip(m_app->settings()->closeKeepsRunning ? tr("Hide (Remindr keeps running in the tray)") : tr("Quit Remindr"));
}

void MainWindow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::PaletteChange) {
        updateIcons();
        refreshAges();
        update();
    }
    QWidget::changeEvent(e);
}

void MainWindow::hideAndRelease()
{
    hide();
    // On Wayland, Qt's shm backing store re-uses buffers across hide/show. If the compositor still holds
    // them (e.g. during the close animation) a quick show can block forever waiting for a release.
    // Destroying the platform window gives the next show() a fresh surface and fresh buffers.
    if (isWayland())
        destroy(true, true);
}

void MainWindow::focusInput()
{
    m_input->setFocus();
}

void MainWindow::rebuild()
{
    const Settings *s = m_app->settings();
    // Old rows may be mid-signal (e.g. an edit commit), so delete them later.
    for (auto *row : m_list->findChildren<TaskRow *>(Qt::FindDirectChildrenOnly)) {
        m_listLayout->removeWidget(row);
        row->hide();
        row->deleteLater();
    }
    const QList<Task> tasks = m_app->store()->openTasks(s->sortOrder);
    int index = 0;
    for (const Task &t : tasks) {
        auto *row = new TaskRow(t, m_list);
        connect(row, &TaskRow::completeRequested, m_app, &App::completeTask);
        connect(row, &TaskRow::removeRequested, m_app, &App::removeTask);
        connect(row, &TaskRow::pinToggleRequested, m_app->store(), &TaskStore::togglePinned);
        connect(row, &TaskRow::editCommitted, m_app->store(), &TaskStore::edit);
        connect(row, &TaskRow::colorRequested, m_app->store(), &TaskStore::setColor);
        m_listLayout->insertWidget(index++, row);
    }
    m_empty->setVisible(tasks.isEmpty());
    m_count->setText(tasks.isEmpty() ? QString() : QStringLiteral("· %1").arg(tasks.size()));
    QPalette p = m_count->palette();
    p.setColor(QPalette::WindowText, Theme::mutedText());
    m_count->setPalette(p);
    m_empty->setPalette(p);
    refreshAges();
    updateIcons();
}

void MainWindow::refreshAges()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (auto *row : m_list->findChildren<TaskRow *>(Qt::FindDirectChildrenOnly))
        row->updateAge(now, m_app->settings()->ageDisplay);
}

void MainWindow::showUndo(const QString &message)
{
    m_undoLabel->setText(message);
    m_undoBar->setVisible(true);
    m_undoTimer.start();
}

void MainWindow::hideUndo()
{
    m_undoTimer.stop();
    m_undoBar->setVisible(false);
}

void MainWindow::updateBlur()
{
    m_blur = KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind) && !qEnvironmentVariableIsSet("REMINDR_NO_BLUR");
    if (QWindow *w = windowHandle()) {
        if (m_blur) {
            QPainterPath path;
            path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Radius, Radius);
            KWindowEffects::enableBlurBehind(w, true, QRegion(path.toFillPolygon().toPolygon()));
        } else {
            KWindowEffects::enableBlurBehind(w, false);
        }
    }
    update();
}

void MainWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor bg = palette().color(QPalette::Window);
    bg.setAlphaF(m_blur ? (Theme::isDark() ? 0.72 : 0.68) : 1.0);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlphaF(0.16);
    p.setPen(QPen(border, 1));
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Radius, Radius);
    if (m_undoBar->isVisible()) {
        QColor ub = palette().color(QPalette::Highlight);
        ub.setAlphaF(0.18);
        p.setPen(Qt::NoPen);
        p.setBrush(ub);
        p.drawRoundedRect(QRectF(m_undoBar->geometry()), 6, 6);
    }
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    e->ignore();
    if (m_app->settings()->closeKeepsRunning)
        m_app->hideWindow();
    else
        m_app->quit();
}

void MainWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    updateBlur();
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    updateBlur();
    if (isVisible())
        m_saveGeometryTimer.start();
}

void MainWindow::moveEvent(QMoveEvent *e)
{
    QWidget::moveEvent(e);
    if (isVisible() && !isWayland())
        m_saveGeometryTimer.start();
}

Qt::Edges MainWindow::edgesAt(const QPoint &pos) const
{
    Qt::Edges edges;
    const int m = ResizeMargin + 2;
    if (pos.x() <= m)
        edges |= Qt::LeftEdge;
    if (pos.x() >= width() - m)
        edges |= Qt::RightEdge;
    if (pos.y() <= m)
        edges |= Qt::TopEdge;
    if (pos.y() >= height() - m)
        edges |= Qt::BottomEdge;
    return edges;
}

static Qt::CursorShape cursorFor(Qt::Edges e)
{
    if (e == (Qt::LeftEdge | Qt::TopEdge) || e == (Qt::RightEdge | Qt::BottomEdge))
        return Qt::SizeFDiagCursor;
    if (e == (Qt::RightEdge | Qt::TopEdge) || e == (Qt::LeftEdge | Qt::BottomEdge))
        return Qt::SizeBDiagCursor;
    if (e & (Qt::LeftEdge | Qt::RightEdge))
        return Qt::SizeHorCursor;
    if (e & (Qt::TopEdge | Qt::BottomEdge))
        return Qt::SizeVerCursor;
    return Qt::ArrowCursor;
}

void MainWindow::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        const Qt::Edges edges = edgesAt(e->position().toPoint());
        if (edges && windowHandle()) {
            windowHandle()->startSystemResize(edges);
            return;
        }
        if (windowHandle()) {
            windowHandle()->startSystemMove();
            return;
        }
    }
    QWidget::mousePressEvent(e);
}

void MainWindow::mouseMoveEvent(QMouseEvent *e)
{
    setCursor(cursorFor(edgesAt(e->position().toPoint())));
    QWidget::mouseMoveEvent(e);
}

void MainWindow::leaveEvent(QEvent *e)
{
    unsetCursor();
    QWidget::leaveEvent(e);
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_titleBar && e->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(e);
        if (me->button() == Qt::LeftButton && windowHandle()) {
            windowHandle()->startSystemMove();
            return true;
        }
    }
    if (o == m_titleBar && e->type() == QEvent::MouseButtonDblClick)
        return true;
    return QWidget::eventFilter(o, e);
}

} // namespace Remindr
