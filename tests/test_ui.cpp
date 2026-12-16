// SPDX-License-Identifier: MIT
// Drives the real window offscreen (QT_QPA_PLATFORM=offscreen, private D-Bus session via dbus-run-session).
#include "app.h"
#include "folderheader.h"
#include "mainwindow.h"
#include "settingsdialog.h"
#include "taskrow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDropEvent>
#include <QContextMenuEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QStyle>
#include <QTest>
#include <QToolButton>

using namespace Remindr;

class TestUi : public QObject
{
    Q_OBJECT
    QTemporaryDir m_home;
    App *m_app = nullptr;

    MainWindow *win() { return m_app->window(); }
    QList<TaskRow *> rows()
    {
        QList<TaskRow *> out;
        for (auto *r : win()->findChildren<TaskRow *>())
            if (r->isVisible())
                out.append(r);
        std::sort(out.begin(), out.end(), [](TaskRow *a, TaskRow *b) {
            return a->mapTo(a->window(), QPoint()).y() < b->mapTo(b->window(), QPoint()).y();
        });
        return out;
    }
    QLineEdit *input() { return win()->findChild<QLineEdit *>(); }
    QWidget *undoBar() { return win()->findChild<QWidget *>(QStringLiteral("UndoBar")); }
    void addTask(const QString &text)
    {
        input()->setFocus();
        QTest::keyClicks(input(), text);
        QTest::keyClick(input(), Qt::Key_Return);
        QCoreApplication::processEvents();
    }
    QStringList rowTexts()
    {
        QStringList out;
        for (auto *r : rows())
            out << r->findChildren<QLabel *>().first()->text();
        return out;
    }
    TaskRow *rowById(const QString &id)
    {
        for (auto *r : rows())
            if (r->taskId() == id && r->isVisible())
                return r;
        return nullptr;
    }

    TaskRow *rowByText(const QString &text)
    {
        for (auto *r : rows())
            if (r->findChild<QLabel *>(QStringLiteral("TaskText"))->text() == text)
                return r;
        return nullptr;
    }
    QString taskIdByText(const QString &text)
    {
        for (const Task &t : m_app->store()->all())
            if (t.text == text && t.isOpen())
                return t.id;
        return {};
    }

    void shot(const QString &name, QWidget *w = nullptr)
    {
        const QString dir = qEnvironmentVariable("REMINDR_SHOTS");
        if (!dir.isEmpty())
            (w ? w : win())->grab().save(dir + QLatin1Char('/') + name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("HOME", m_home.path().toUtf8()); // default export folder is ~/Documents/Remindr: keep it in the sandbox
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toUtf8());
        qputenv("REMINDR_NO_KWIN", "1");
        m_app = new App;
        QVERIFY(m_app->start({}));
        QVERIFY(QTest::qWaitForWindowExposed(win()));
        QVERIFY(win()->isVisible());
    }

    void addViaEnter()
    {
        addTask(QStringLiteral("First task"));
        addTask(QStringLiteral("Second task with a much longer description that has to wrap"));
        addTask(QStringLiteral("   ")); // ignored
        QCOMPARE(rowTexts(), QStringList({QStringLiteral("First task"), QStringLiteral("Second task with a much longer description that has to wrap")}));
        QVERIFY(input()->text().isEmpty());
        QVERIFY(QFile::exists(m_home.filePath(QStringLiteral("data/local.remindr.tasks/tasks.json"))));
        shot(QStringLiteral("added.png"));
    }

    void completeShowsUndoAndCtrlZRestores()
    {
        auto *check = rows().first()->findChild<QCheckBox *>();
        QTest::mouseClick(check, Qt::LeftButton, {}, QPoint(5, check->height() / 2));
        QTRY_COMPARE(rows().size(), 1);
        QVERIFY(undoBar()->isVisible());
        QVERIFY(undoBar()->findChild<QLabel *>()->text().contains(QStringLiteral("First task")));
        shot(QStringLiteral("undo-bar.png"));
        QTest::keyClick(win(), Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(rows().size(), 2);
        QVERIFY(!undoBar()->isVisible());
    }

    void removeAndUndoButton()
    {
        TaskRow *row = rows().last();
        QTest::mouseMove(row);
        auto buttons = row->findChildren<QToolButton *>();
        QToolButton *remove = nullptr;
        for (auto *b : buttons)
            if (b->toolTip().startsWith(QStringLiteral("Remove")))
                remove = b;
        QVERIFY(remove);
        remove->click();
        QTRY_COMPARE(rows().size(), 1);
        QVERIFY(undoBar()->isVisible());
        undoBar()->findChild<QPushButton *>()->click();
        QTRY_COMPARE(rows().size(), 2);
    }

    void editWithEnterAndCancelWithEsc()
    {
        QTRY_VERIFY(!rows().isEmpty());
        TaskRow *row = rows().first();
        QLabel *label = row->findChildren<QLabel *>().first();
        QTest::mouseDClick(label, Qt::LeftButton);
        auto *editor = row->findChild<QLineEdit *>();
        QVERIFY(editor->isVisible());
        editor->selectAll();
        QTest::keyClicks(editor, QStringLiteral("Renamed"));
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_VERIFY(rowTexts().contains(QStringLiteral("Renamed")));

        row = rows().first();
        label = row->findChildren<QLabel *>().first();
        QTest::mouseDClick(label, Qt::LeftButton);
        editor = row->findChild<QLineEdit *>();
        editor->selectAll();
        QTest::keyClicks(editor, QStringLiteral("Should not stick"));
        QTest::keyClick(editor, Qt::Key_Escape);
        QCoreApplication::processEvents();
        QVERIFY(rowTexts().contains(QStringLiteral("Renamed")));
        QVERIFY(!rowTexts().contains(QStringLiteral("Should not stick")));
    }

    void pinMovesToTop()
    {
        QCOMPARE(rowTexts().value(0), QStringLiteral("Renamed"));
        TaskRow *second = rows().last();
        QToolButton *pin = nullptr;
        for (auto *b : second->findChildren<QToolButton *>())
            if (b->toolTip().startsWith(QStringLiteral("Pin")))
                pin = b;
        QVERIFY(pin);
        pin->click();
        QTRY_COMPARE(rowTexts().value(0), QStringLiteral("Second task with a much longer description that has to wrap"));
        addTask(QStringLiteral("Third"));
        QTRY_COMPARE(rowTexts().size(), 3);
        QCOMPARE(rowTexts().value(0), QStringLiteral("Second task with a much longer description that has to wrap")); // still above unpinned
        shot(QStringLiteral("pinned.png"));
    }

    void hoverSwapsAgeForButtons()
    {
        QTRY_VERIFY(!rows().isEmpty());
        TaskRow *row = rows().first();
        auto *stack = row->findChild<QStackedWidget *>();
        QEvent leave0(QEvent::Leave); // the test cursor may still sit over this row
        QCoreApplication::sendEvent(row, &leave0);
        QCOMPARE(stack->currentIndex(), 0);
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), QPointF(5, 5));
        QCoreApplication::sendEvent(row, &enter);
        QCOMPARE(stack->currentIndex(), 1);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(row, &leave);
        QCOMPARE(stack->currentIndex(), 0);
    }

    void rowContentsShareOneCenterLine()
    {
        QTRY_VERIFY(!rows().isEmpty());
        QEvent leave(QEvent::Leave);
        for (TaskRow *row : rows()) {
            QApplication::sendEvent(row, &leave); // show the age label, not the hover buttons
            auto *text = row->findChild<QLabel *>(QStringLiteral("TaskText"));
            auto *age = row->findChild<QLabel *>(QStringLiteral("TaskAge"));
            auto *check = row->findChild<QCheckBox *>();
            QTRY_VERIFY(age->isVisible());
            const int firstLine = text->mapTo(row, QPoint(0, text->contentsMargins().top() + text->fontMetrics().height() / 2)).y();
            const int ageMid = age->mapTo(row, age->rect().center()).y();
            const int checkMid = check->mapTo(row, check->rect().center()).y();
            QVERIFY2(qAbs(firstLine - ageMid) <= 1, qPrintable(QStringLiteral("text %1 vs age %2").arg(firstLine).arg(ageMid)));
            QVERIFY2(qAbs(checkMid - ageMid) <= 1, qPrintable(QStringLiteral("check %1 vs age %2").arg(checkMid).arg(ageMid)));
        }
        // A one-line row has the same space above and below its text.
        TaskRow *one = rows().last();
        auto *text = one->findChild<QLabel *>(QStringLiteral("TaskText"));
        const QRect r = text->geometry();
        QVERIFY(qAbs(r.top() - (one->height() - r.bottom() - 1)) <= 2);
    }

    void colorFromRightClickMenu()
    {
        QTRY_VERIFY(!rows().isEmpty());
        TaskRow *row = rows().first();
        const QString id = row->taskId();

        // A real right-click opens a menu with the 8 swatches.
        QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(20, 5), row->mapToGlobal(QPoint(20, 5)));
        QApplication::sendEvent(row, &ev);
        QMenu *menu = nullptr;
        QTRY_VERIFY((menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())));
        int swatches = 0;
        for (auto *b : menu->findChildren<QToolButton *>())
            swatches += b->objectName().startsWith(QStringLiteral("swatch-"));
        QCOMPARE(swatches, 8);
        auto *blue = menu->findChild<QToolButton *>(QStringLiteral("swatch-blue"));
        QVERIFY(blue);
        shot(QStringLiteral("color-menu.png"), menu);
        blue->click();
        QTRY_VERIFY(!QApplication::activePopupWidget());
        QTRY_COMPARE(m_app->store()->find(id)->color, QStringLiteral("blue"));

        // "No Color" clears it again.
        TaskRow *again = nullptr;
        QTRY_VERIFY((again = rowById(id)));
        QMenu *m2 = again->createContextMenu();
        auto *none = m2->findChild<QAction *>(QStringLiteral("swatch-none"));
        QVERIFY(none && none->isEnabled());
        none->trigger();
        QTRY_VERIFY(m_app->store()->find(id)->color.isEmpty());
        QTRY_VERIFY(rowById(id));

        m_app->store()->setColor(id, QStringLiteral("green"));
        QTRY_VERIFY(rowById(id));
        shot(QStringLiteral("colored.png"));
    }

    void settingsWithoutKWinHidesChosenApps()
    {
        m_app->openSettings();
        SettingsDialog *dlg = m_app->settingsDialog();
        QVERIFY(dlg);
        QRadioButton *chosen = nullptr;
        for (auto *rb : dlg->findChildren<QRadioButton *>())
            if (rb->text().startsWith(QStringLiteral("Only above")))
                chosen = rb;
        QVERIFY(chosen);
        QVERIFY(chosen->isHidden());
        bool explained = false;
        for (auto *l : dlg->findChildren<QLabel *>())
            explained |= l->text().contains(QStringLiteral("KWin script"));
        QVERIFY(explained);
        bool sharingExplained = false;
        for (auto *l : dlg->findChildren<QLabel *>())
            sharingExplained |= l->text().contains(QStringLiteral("share a single window"));
        QVERIFY(sharingExplained);
        const QString dir = qEnvironmentVariable("REMINDR_SHOTS");
        if (!dir.isEmpty())
            dlg->grab().save(dir + QStringLiteral("/settings.png"));
        dlg->close();
    }

    void closeHidesWhenKeepRunning()
    {
        QVERIFY(m_app->settings()->closeKeepsRunning);
        win()->close();
        QTRY_VERIFY(!win()->isVisible());
        m_app->toggleWindow();
        QTRY_VERIFY(win()->isVisible());
        m_app->toggleWindow();
        QTRY_VERIFY(!win()->isVisible());
        m_app->showWindow();
        QTRY_VERIFY(win()->isVisible());
    }

    void darkAndLightAppearance()
    {
        m_app->settings()->appearance = Appearance::Dark;
        m_app->settings()->commit();
        m_app->applySettings();
        QTRY_VERIFY(win()->palette().color(QPalette::Window).lightness() < 128); // palette change is delivered via the event loop
        shot(QStringLiteral("dark.png"));
        m_app->settings()->appearance = Appearance::Light;
        m_app->settings()->commit();
        m_app->applySettings();
        QTRY_VERIFY(win()->palette().color(QPalette::Window).lightness() > 128);
        shot(QStringLiteral("light.png"));
    }

    void launchAtLoginWritesAutostartEntry()
    {
        const QString file = m_home.filePath(QStringLiteral("config/autostart/local.remindr.tasks.desktop"));
        QVERIFY(!QFile::exists(file));
        m_app->setLaunchAtLogin(true);
        QTRY_VERIFY(QFile::exists(file));
        QVERIFY(m_app->settings()->launchAtLogin);
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray content = f.readAll();
        QVERIFY(content.contains("[Desktop Entry]"));
        QVERIFY(content.contains("--autostart"));
        m_app->setLaunchAtLogin(false);
        QTRY_VERIFY(!QFile::exists(file));
        QVERIFY(!m_app->settings()->launchAtLogin);
    }

    void folders()
    {
        TaskStore *store = m_app->store();
        // New Folder starts renaming right away.
        win()->newFolder();
        QCOMPARE(store->folders().size(), 1);
        const QString work = store->folders().first().id;
        FolderHeader *header = win()->folderHeader(work);
        QVERIFY(header && header->isRenaming());
        auto *editor = header->findChild<QLineEdit *>();
        QTest::keyClicks(editor, QStringLiteral("Work"));
        QTest::keyClick(editor, Qt::Key_Return);
        QTRY_COMPARE(store->findFolder(work)->name, QStringLiteral("Work"));

        // "+" on the header makes the input add into the folder until Esc.
        QTRY_VERIFY((header = win()->folderHeader(work)));
        auto *plus = header->findChild<QToolButton *>();
        QVERIFY(plus);
        plus->click();
        QTRY_COMPARE(win()->addTarget(), work);
        QVERIFY(input()->placeholderText().contains(QStringLiteral("Work")));
        addTask(QStringLiteral("Folder task"));
        QString taskId;
        QTRY_VERIFY(!(taskId = taskIdByText(QStringLiteral("Folder task"))).isEmpty());
        QCOMPARE(store->find(taskId)->folderId, work);
        QTest::keyClick(input(), Qt::Key_Escape);
        QVERIFY(win()->addTarget().isEmpty());
        addTask(QStringLiteral("Loose task"));
        QTRY_VERIFY(!taskIdByText(QStringLiteral("Loose task")).isEmpty());
        QVERIFY(store->find(taskIdByText(QStringLiteral("Loose task")))->folderId.isEmpty());
        QTRY_VERIFY(win()->folderHeader(work) && win()->folderHeader(work)->isVisible());
        shot(QStringLiteral("folders.png"));

        // Clicking the header collapses and expands it; collapsed tasks are hidden.
        QTRY_VERIFY((header = win()->folderHeader(work)));
        QTest::mouseClick(header, Qt::LeftButton, {}, QPoint(30, header->height() / 2));
        QTRY_VERIFY(store->findFolder(work)->collapsed);
        QTRY_VERIFY(!rowTexts().contains(QStringLiteral("Folder task")));
        QTRY_VERIFY(win()->folderHeader(work) && win()->folderHeader(work)->isVisible());
        QTRY_VERIFY(rowTexts().contains(QStringLiteral("Loose task")));
        shot(QStringLiteral("collapsed.png"));
        QTRY_VERIFY((header = win()->folderHeader(work)));
        header->setFocus();
        QTest::keyClick(header, Qt::Key_Space);
        QTRY_VERIFY(!store->findFolder(work)->collapsed);
        QTRY_VERIFY(rowTexts().contains(QStringLiteral("Folder task")));

        // Move to Folder from the right-click menu.
        TaskRow *loose = nullptr;
        QTRY_VERIFY2((loose = rowByText(QStringLiteral("Loose task"))), qPrintable(rowTexts().join(QStringLiteral(" | "))));
        QMenu *menu = loose->createContextMenu();
        auto *move = menu->findChild<QMenu *>(QStringLiteral("moveToFolder"));
        QVERIFY(move);
        QAction *toWork = nullptr;
        for (QAction *a : move->actions())
            if (a->text() == QStringLiteral("Work"))
                toWork = a;
        QVERIFY(toWork);
        toWork->trigger();
        QTRY_COMPARE(store->find(taskIdByText(QStringLiteral("Loose task")))->folderId, work);

        // Dropping a dragged task outside any folder takes it out; onto the header puts it back.
        QTRY_VERIFY(rowByText(QStringLiteral("Loose task")));
        QWidget *list = rowByText(QStringLiteral("Loose task"))->parentWidget()->parentWidget();
        const QString looseId = taskIdByText(QStringLiteral("Loose task"));
        auto drop = [&](QWidget *target, QPoint at) {
            QMimeData mime;
            mime.setData(QString::fromLatin1(TaskRow::DragMimeType), looseId.toUtf8());
            const QPointF p = target->mapTo(list, at);
            QDragEnterEvent enter(p.toPoint(), Qt::MoveAction, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(list, &enter);
            QVERIFY(enter.isAccepted());
            QDropEvent dropEv(p, Qt::MoveAction, &mime, Qt::LeftButton, {});
            QApplication::sendEvent(list, &dropEv);
            QVERIFY(dropEv.isAccepted());
        };
        addTask(QStringLiteral("Anchor task"));
        TaskRow *anchor = nullptr;
        QTRY_VERIFY((anchor = rowByText(QStringLiteral("Anchor task"))));
        QVERIFY(anchor->parentWidget() == list); // a task outside folders
        drop(anchor, QPoint(10, 5));
        QTRY_VERIFY(store->find(looseId)->folderId.isEmpty());
        QTRY_VERIFY((header = win()->folderHeader(work)));
        drop(header, QPoint(30, 5));
        QTRY_COMPARE(store->find(looseId)->folderId, work);

        // Delete shows the undo bar; Ctrl+Z brings the folder and its tasks back.
        QTRY_VERIFY(win()->folderHeader(work));
        m_app->deleteFolder(work);
        QVERIFY(store->folders().isEmpty());
        QTRY_VERIFY(undoBar()->isVisible());
        QVERIFY2(undoBar()->findChild<QLabel *>()->text().contains(QStringLiteral("2 tasks moved out")), qPrintable(undoBar()->findChild<QLabel *>()->text()));
        QTest::keySequence(win(), QKeySequence::Undo);
        QTRY_COMPARE(store->folders().size(), 1);
        QCOMPARE(store->find(looseId)->folderId, work);
        QTRY_VERIFY(win()->folderHeader(work));
    }

    QMenu *rightClick(QWidget *w, QPoint at)
    {
        QContextMenuEvent ev(QContextMenuEvent::Mouse, at, w->mapToGlobal(at));
        QApplication::sendEvent(w, &ev);
        QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            QTest::qWait(50), menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        return menu;
    }
    QAction *actionNamed(QMenu *menu, const QString &name)
    {
        for (QAction *a : menu->actions())
            if (a->objectName() == name)
                return a;
        return nullptr;
    }

    void typedFoldersAndRightClickMenus()
    {
        TaskStore *store = m_app->store();
        const int before = int(store->folders().size());
        // "Name:" in the input makes a folder and adds the following tasks to it.
        addTask(QStringLiteral("Groceries:"));
        QTRY_COMPARE(int(store->folders().size()), before + 1);
        const QString groceries = store->folders().last().id;
        QCOMPARE(store->findFolder(groceries)->name, QStringLiteral("Groceries"));
        QCOMPARE(win()->addTarget(), groceries);
        QVERIFY(taskIdByText(QStringLiteral("Groceries:")).isEmpty());
        addTask(QStringLiteral("Milk"));
        QTRY_VERIFY(!taskIdByText(QStringLiteral("Milk")).isEmpty());
        QCOMPARE(store->find(taskIdByText(QStringLiteral("Milk")))->folderId, groceries);
        // An existing name (any case) picks that folder instead of making another.
        addTask(QStringLiteral("work:"));
        QCOMPARE(int(store->folders().size()), before + 1);
        QCOMPARE(store->findFolder(win()->addTarget())->name, QStringLiteral("Work"));
        // A colon inside the text is just a task.
        QTest::keyClick(input(), Qt::Key_Escape);
        addTask(QStringLiteral("Call Bob: invoice"));
        QTRY_VERIFY(!taskIdByText(QStringLiteral("Call Bob: invoice")).isEmpty());
        QCOMPARE(int(store->folders().size()), before + 1);

        // Right-click on empty space below the list: New Task / New Folder.
        QTRY_VERIFY(rowByText(QStringLiteral("Call Bob: invoice")));
        QWidget *list = rowByText(QStringLiteral("Call Bob: invoice"))->parentWidget();
        QMenu *menu = rightClick(list, QPoint(20, list->height() - 3));
        QVERIFY(menu);
        shot(QStringLiteral("list-menu.png"), menu);
        QVERIFY(actionNamed(menu, QStringLiteral("newFolder")));
        QAction *newTask = actionNamed(menu, QStringLiteral("newTask"));
        QVERIFY(newTask);
        QCOMPARE(newTask->text(), QStringLiteral("New Task"));
        win()->setAddTarget(groceries);
        newTask->trigger();
        menu->close();
        QVERIFY(win()->addTarget().isEmpty());
        QTRY_VERIFY(input()->hasFocus());

        // Inside a folder, the task goes into that folder.
        TaskRow *milk = nullptr;
        QTRY_VERIFY((milk = rowByText(QStringLiteral("Milk"))));
        QWidget *body = milk->parentWidget();
        QCOMPARE(body->objectName(), QStringLiteral("FolderBody"));
        menu = rightClick(body, QPoint(2, body->height() - 2));
        QVERIFY(menu);
        QCOMPARE(actionNamed(menu, QStringLiteral("newTask"))->text(), QStringLiteral("New Task in “Groceries”"));
        actionNamed(menu, QStringLiteral("newTask"))->trigger();
        menu->close();
        QCOMPARE(win()->addTarget(), groceries);

        // A task's own menu has both too. (Each change rebuilds the list, deleting the row and its menu.)
        QTest::keyClick(input(), Qt::Key_Escape);
        QVERIFY(win()->addTarget().isEmpty());
        actionNamed(milk->createContextMenu(), QStringLiteral("newTask"))->trigger();
        QTRY_COMPARE(win()->addTarget(), groceries); // emitted after the menu closes
        QTRY_VERIFY((milk = rowByText(QStringLiteral("Milk"))));
        actionNamed(milk->createContextMenu(), QStringLiteral("newFolder"))->trigger();
        QTRY_COMPARE(int(store->folders().size()), before + 2);
        const QString made = store->folders().last().id;
        QTRY_VERIFY(win()->folderHeader(made) && win()->folderHeader(made)->isRenaming());
        QTest::keyClick(win()->folderHeader(made)->findChild<QLineEdit *>(), Qt::Key_Escape);
        QVERIFY(store->find(taskIdByText(QStringLiteral("Milk")))->folderId == groceries); // not moved

        // A folder header's menu, and the input's own menu.
        FolderHeader *header = nullptr;
        QTRY_VERIFY((header = win()->folderHeader(groceries)));
        QMenu *headerMenu = header->createContextMenu();
        QVERIFY(actionNamed(headerMenu, QStringLiteral("newFolder")));
        // Folders take a color from the same swatches as tasks.
        auto *swatch = headerMenu->findChild<QToolButton *>(QStringLiteral("swatch-teal"));
        QVERIFY(swatch);
        headerMenu->popup(header->mapToGlobal(QPoint(10, 10)));
        QTest::qWait(30);
        shot(QStringLiteral("folder-menu.png"), headerMenu);
        swatch->click();
        QTRY_COMPARE(store->findFolder(groceries)->color, QStringLiteral("teal"));
        QTRY_VERIFY(win()->folderHeader(groceries) && win()->folderHeader(groceries)->isVisible());
        QTRY_VERIFY(rowByText(QStringLiteral("Milk")));
        shot(QStringLiteral("folder-colored.png"));
        QTRY_VERIFY((header = win()->folderHeader(groceries)));
        headerMenu = header->createContextMenu();
        QAction *none = actionNamed(headerMenu, QStringLiteral("swatch-none"));
        QVERIFY(none && none->isEnabled());
        delete headerMenu;
        menu = rightClick(input(), QPoint(10, 5));
        QVERIFY(menu);
        bool hasNewFolder = false;
        for (QAction *a : menu->actions())
            hasNewFolder |= a->text() == QStringLiteral("New Folder");
        QVERIFY(hasNewFolder);
        QVERIFY(menu->actions().size() > 3); // still has cut/copy/paste
        menu->close();
    }

    void exportsWritten()
    {
        const QString folder = m_app->settings()->effectiveExportFolder();
        QFile md(folder + QStringLiteral("/Remindr.md"));
        QVERIFY(md.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(md.readAll());
        QVERIFY(content.contains(QStringLiteral("- [ ] 📌 Second task")));
        QVERIFY(content.contains(QStringLiteral("- [ ] Renamed")));
        QVERIFY(QFile::exists(folder + QStringLiteral("/Remindr.docx")));
    }

    void cleanupTestCase()
    {
        delete m_app;
    }
};

QTEST_MAIN(TestUi)
#include "test_ui.moc"
