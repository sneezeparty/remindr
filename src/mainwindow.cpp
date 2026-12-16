// SPDX-License-Identifier: MIT
#include "mainwindow.h"
#include "app.h"
#include "folderheader.h"
#include "settings.h"
#include "taskrow.h"
#include "theme.h"

#include <KWindowEffects>

#include <QApplication>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMimeData>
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

namespace {
// The indented area under a folder header. A colored folder draws a thin line of its color down the left.
class FolderBody : public QWidget
{
public:
    FolderBody(const QColor &color, QWidget *parent)
        : QWidget(parent)
        , m_color(color)
    {
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_color.isValid())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        QColor c = m_color;
        c.setAlphaF(0.55);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(5, 2, 2, height() - 6), 1, 1);
    }

private:
    QColor m_color;
};
} // namespace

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
    menu->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N), this, [this] {
        newFolder();
    });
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
    m_input->setClearButtonEnabled(true);
    m_input->setAccessibleName(tr("New task"));
    m_input->installEventFilter(this);
    m_clearTargetAction = m_input->addAction(QIcon::fromTheme(QStringLiteral("folder")), QLineEdit::LeadingPosition);
    m_clearTargetAction->setVisible(false);
    connect(m_clearTargetAction, &QAction::triggered, this, [this] {
        setAddTarget(QString());
    });
    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        const QString text = m_input->text();
        m_input->clear();
        submitInput(text);
    });
    updateInputPlaceholder();
    root->addWidget(m_input);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_list = new QWidget;
    m_list->setAutoFillBackground(false);
    m_list->setAcceptDrops(true); // tasks dragged onto a folder (or outside one) land here
    m_list->installEventFilter(this);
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

void MainWindow::setAddTarget(const QString &folderId)
{
    m_addTarget = m_app->store()->findFolder(folderId) ? folderId : QString();
    updateInputPlaceholder();
}

void MainWindow::updateInputPlaceholder()
{
    const auto f = m_app->store()->findFolder(m_addTarget);
    if (!f)
        m_addTarget.clear();
    m_input->setPlaceholderText(f ? tr("Add to “%1” and press Enter").arg(f->name) : tr("Add a task, or type “Name:” for a folder"));
    m_input->setAccessibleName(f ? tr("New task in “%1”").arg(f->name) : tr("New task"));
    m_clearTargetAction->setVisible(bool(f));
    if (f)
        m_clearTargetAction->setToolTip(tr("Adding to “%1”. Click or press Esc to add outside folders.").arg(f->name));
}

FolderHeader *MainWindow::folderHeader(const QString &folderId) const
{
    // Only the current rebuild's headers; older ones may still exist, waiting to be deleted.
    for (const QPointer<QWidget> &w : m_items)
        if (auto *h = qobject_cast<FolderHeader *>(w.data()); h && h->folderId() == folderId)
            return h;
    return nullptr;
}

void MainWindow::startNewTask(const QString &folderId)
{
    if (!folderId.isEmpty())
        m_app->store()->setFolderCollapsed(folderId, false);
    setAddTarget(folderId);
    activateWindow();
    focusInput();
}

void MainWindow::submitInput(const QString &text)
{
    TaskStore *store = m_app->store();
    const QString t = text.simplified();
    if (t.size() > 1 && t.endsWith(QLatin1Char(':'))) {
        // "Groceries:" makes a folder (or picks the one with that name) and adds the next tasks to it.
        const QString name = t.chopped(1).trimmed();
        QString id;
        for (const Folder &f : store->folders())
            if (f.name.compare(name, Qt::CaseInsensitive) == 0) {
                id = f.id;
                break;
            }
        if (id.isEmpty())
            id = store->addFolder(name);
        store->setFolderCollapsed(id, false);
        setAddTarget(id);
        if (FolderHeader *h = folderHeader(id))
            m_scroll->ensureWidgetVisible(h);
        return;
    }
    const QString target = m_addTarget;
    if (store->add(t, QDateTime::currentDateTimeUtc(), target).isEmpty()) // blank input is ignored
        return;
    store->setFolderCollapsed(target, false); // show where the new task went
}

QMenu *MainWindow::createListMenu(const QString &folderId)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto f = m_app->store()->findFolder(folderId);
    QAction *task = menu->addAction(QIcon::fromTheme(QStringLiteral("list-add")),
                                    f ? tr("New Task in “%1”").arg(f->name) : tr("New Task"), this, [this, id = f ? folderId : QString()] {
                                        startNewTask(id);
                                    });
    task->setObjectName(QStringLiteral("newTask"));
    QAction *folder = menu->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder"), this, [this] {
        newFolder();
    });
    folder->setObjectName(QStringLiteral("newFolder"));
    return menu;
}

void MainWindow::contextMenuEvent(QContextMenuEvent *e)
{
    // Right-clicks that no child handled: empty list space, folder bodies, the title bar, the window edge.
    QString folderId;
    for (QWidget *w = childAt(e->pos()); w && w != this; w = w->parentWidget()) {
        const QVariant id = w->property(FolderHeader::FolderIdProperty);
        if (id.isValid()) {
            folderId = id.toString();
            break;
        }
    }
    createListMenu(folderId)->popup(e->globalPos());
    e->accept();
}

void MainWindow::newFolder(const QString &taskId)
{
    TaskStore *store = m_app->store();
    const QString id = store->addFolder(tr("New Folder"));
    if (!taskId.isEmpty())
        store->setTaskFolder(taskId, id);
    if (FolderHeader *h = folderHeader(id)) {
        m_scroll->ensureWidgetVisible(h);
        h->startRename();
    }
}

void MainWindow::rebuild()
{
    const Settings *s = m_app->settings();
    TaskStore *store = m_app->store();
    // Old widgets may be mid-signal (e.g. an edit commit), so delete them later.
    for (const QPointer<QWidget> &w : std::as_const(m_items)) {
        if (!w)
            continue;
        m_listLayout->removeWidget(w);
        w->hide();
        w->deleteLater();
    }
    m_items.clear();

    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QList<Folder> folders = store->folders();
    int index = 0;
    auto makeRow = [&](const Task &t, QWidget *parent) {
        auto *row = new TaskRow(t, parent);
        row->setFolderChoices(folders);
        connect(row, &TaskRow::completeRequested, m_app, &App::completeTask);
        connect(row, &TaskRow::removeRequested, m_app, &App::removeTask);
        connect(row, &TaskRow::pinToggleRequested, store, &TaskStore::togglePinned);
        connect(row, &TaskRow::editCommitted, store, &TaskStore::edit);
        connect(row, &TaskRow::colorRequested, store, &TaskStore::setColor);
        connect(row, &TaskRow::folderRequested, store, &TaskStore::setTaskFolder);
        connect(row, &TaskRow::newFolderRequested, this, &MainWindow::newFolder);
        connect(row, &TaskRow::newTaskRequested, this, &MainWindow::startNewTask);
        return row;
    };

    // Tasks outside folders first, then each folder: a header and (unless collapsed) an indented body.
    for (const Task &t : store->openTasks(s->sortOrder, QString())) {
        auto *row = makeRow(t, m_list);
        m_listLayout->insertWidget(index++, row);
        m_items.append(row);
    }
    for (int i = 0; i < folders.size(); ++i) {
        const Folder &f = folders[i];
        const QList<Task> tasks = store->openTasks(s->sortOrder, f.id);
        const int stale = int(std::count_if(tasks.begin(), tasks.end(), [&](const Task &t) {
            return isStale(t.createdAt, now);
        }));
        auto *header = new FolderHeader(f, int(tasks.size()), stale, i > 0, i + 1 < folders.size(), m_list);
        connect(header, &FolderHeader::toggleRequested, this, [this, store](const QString &id) {
            const auto folder = store->findFolder(id);
            if (!folder)
                return;
            QWidget *focus = QApplication::focusWidget();
            const bool hadFocus = focus && focus->property(FolderHeader::FolderIdProperty).toString() == id;
            store->setFolderCollapsed(id, !folder->collapsed);
            if (FolderHeader *h = folderHeader(id); h && hadFocus)
                h->setFocus(); // the header was rebuilt; keep keyboard focus on it
        });
        connect(header, &FolderHeader::addHereRequested, this, &MainWindow::startNewTask);
        connect(header, &FolderHeader::newFolderRequested, this, [this] {
            newFolder();
        });
        connect(header, &FolderHeader::colorRequested, store, &TaskStore::setFolderColor);
        connect(header, &FolderHeader::renameCommitted, store, &TaskStore::renameFolder);
        connect(header, &FolderHeader::moveRequested, store, &TaskStore::moveFolder);
        connect(header, &FolderHeader::deleteRequested, m_app, &App::deleteFolder);
        m_listLayout->insertWidget(index++, header);
        m_items.append(header);

        auto *body = new FolderBody(Theme::taskColor(f.color), m_list);
        body->setObjectName(QStringLiteral("FolderBody"));
        body->setProperty(FolderHeader::FolderIdProperty, f.id);
        auto *bl = new QVBoxLayout(body);
        bl->setContentsMargins(14, 1, 0, 4);
        bl->setSpacing(1);
        for (const Task &t : tasks)
            bl->addWidget(makeRow(t, body));
        if (tasks.isEmpty()) {
            auto *hint = new QLabel(tr("Empty. Drag tasks here, or click + to add one."), body);
            hint->setWordWrap(true);
            QFont small = hint->font();
            small.setPointSizeF(small.pointSizeF() * 0.9);
            hint->setFont(small);
            QPalette hp = hint->palette();
            hp.setColor(QPalette::WindowText, Theme::mutedText());
            hint->setPalette(hp);
            hint->setContentsMargins(6, 2, 0, 2);
            bl->addWidget(hint);
        }
        body->setVisible(!f.collapsed);
        m_listLayout->insertWidget(index++, body);
        m_items.append(body);
    }
    updateInputPlaceholder();
    const QList<Task> tasks = store->openTasks(s->sortOrder);
    m_empty->setVisible(tasks.isEmpty() && folders.isEmpty());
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
    for (auto *row : m_list->findChildren<TaskRow *>())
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

std::optional<QString> MainWindow::dropFolderAt(const QPoint &listPos) const
{
    // The folder header or body under the cursor, or "" (no folder) anywhere else in the list.
    for (QWidget *w = m_list->childAt(listPos); w && w != m_list; w = w->parentWidget()) {
        const QVariant id = w->property(FolderHeader::FolderIdProperty);
        if (id.isValid())
            return id.toString();
    }
    return QString();
}

void MainWindow::setDropHighlight(const QString &folderId)
{
    for (auto *h : m_list->findChildren<FolderHeader *>())
        h->setDropHighlight(!folderId.isEmpty() && h->folderId() == folderId);
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_list) {
        const QByteArray mime(TaskRow::DragMimeType);
        switch (e->type()) {
        case QEvent::DragEnter:
        case QEvent::DragMove: {
            auto *de = static_cast<QDragMoveEvent *>(e);
            if (!de->mimeData()->hasFormat(QString::fromLatin1(mime)))
                return false;
            const auto target = dropFolderAt(de->position().toPoint());
            setDropHighlight(target.value_or(QString()));
            de->setDropAction(Qt::MoveAction);
            de->accept();
            return true;
        }
        case QEvent::DragLeave:
            setDropHighlight(QString());
            return false;
        case QEvent::Drop: {
            auto *de = static_cast<QDropEvent *>(e);
            setDropHighlight(QString());
            if (!de->mimeData()->hasFormat(QString::fromLatin1(mime)))
                return false;
            const QString taskId = QString::fromUtf8(de->mimeData()->data(QString::fromLatin1(mime)));
            const auto target = dropFolderAt(de->position().toPoint());
            de->setDropAction(Qt::MoveAction);
            de->accept();
            if (target) {
                // Rebuilding deletes the dragged row; do it after the drag has finished.
                QTimer::singleShot(0, this, [this, taskId, folderId = *target] {
                    m_app->store()->setTaskFolder(taskId, folderId);
                });
            }
            return true;
        }
        default:
            break;
        }
    }
    if (o == m_input && e->type() == QEvent::ContextMenu) {
        // The usual cut/copy/paste menu, plus New Folder.
        auto *ce = static_cast<QContextMenuEvent *>(e);
        QMenu *menu = m_input->createStandardContextMenu();
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addSeparator();
        menu->addAction(QIcon::fromTheme(QStringLiteral("folder-new")), tr("New Folder"), this, [this] {
            newFolder();
        });
        menu->popup(ce->globalPos());
        return true;
    }
    if (o == m_input && e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape && !m_addTarget.isEmpty()) {
        setAddTarget(QString());
        return true;
    }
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
