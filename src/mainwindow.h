// SPDX-License-Identifier: MIT
#pragma once

#include "taskstore.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <optional>

class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace Remindr {

class App;
class FolderHeader;
class TaskRow;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(App *app);
    void rebuild();
    void refreshAges();
    void showUndo(const QString &message);
    void hideUndo();
    void updateBlur();
    void focusInput();
    // New tasks typed in the input go into this folder until cleared ("" = no folder).
    void setAddTarget(const QString &folderId);
    QString addTarget() const { return m_addTarget; }
    // Creates a folder (optionally moving a task into it) and starts renaming it.
    void newFolder(const QString &taskId = {});
    FolderHeader *folderHeader(const QString &folderId) const;
    // Opens (if needed) the folder and puts the cursor in the input, adding there.
    void startNewTask(const QString &folderId = {});
    // Handles a line typed in the input: "Name:" opens or creates a folder, anything else is a task.
    void submitInput(const QString &text);
    // The menu for right-clicks outside a task or folder header ("" = not inside a folder).
    QMenu *createListMenu(const QString &folderId);
    // Hides the window and frees its native surface and buffers (see App::hideWindow).
    void hideAndRelease();

protected:
    void paintEvent(QPaintEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void moveEvent(QMoveEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void changeEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    Qt::Edges edgesAt(const QPoint &pos) const;
    std::optional<QString> dropFolderAt(const QPoint &listPos) const; // nullopt = not a drop target
    void setDropHighlight(const QString &folderId);
    void updateInputPlaceholder();
    void updateIcons();

    App *m_app;
    QWidget *m_titleBar;
    QLabel *m_title;
    QLabel *m_count;
    QToolButton *m_menuBtn;
    QToolButton *m_closeBtn;
    QLineEdit *m_input;
    QScrollArea *m_scroll;
    QWidget *m_list;
    QVBoxLayout *m_listLayout;
    QLabel *m_empty;
    QList<QPointer<QWidget>> m_items; // rows, headers and folder bodies made by rebuild()
    QString m_addTarget;
    QAction *m_clearTargetAction = nullptr;
    QWidget *m_undoBar;
    QLabel *m_undoLabel;
    QPushButton *m_undoBtn;
    QTimer m_undoTimer;
    QTimer m_ageTimer;
    QTimer m_saveGeometryTimer;
    bool m_blur = false;
    static constexpr int ResizeMargin = 6;
    static constexpr int Radius = 10;
};

} // namespace Remindr
