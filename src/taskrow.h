// SPDX-License-Identifier: MIT
#pragma once

#include "taskstore.h"

#include <QFrame>

class QCheckBox;
class QMenu;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QToolButton;

namespace Remindr {

class TaskRow : public QFrame
{
    Q_OBJECT
public:
    TaskRow(const Task &task, QWidget *parent = nullptr);
    QString taskId() const { return m_task.id; }
    void updateAge(const QDateTime &now, AgeDisplay mode);
    void startEdit();
    bool isEditing() const;
    // The right-click menu: a row of color swatches, then Edit / Pin / Remove. Public for tests.
    QMenu *createContextMenu();
    // Folders offered under "Move to Folder" in the right-click menu.
    void setFolderChoices(const QList<Folder> &folders) { m_folderChoices = folders; }

    static constexpr const char *DragMimeType = "application/x-remindr-task-id";

Q_SIGNALS:
    void completeRequested(const QString &id);
    void removeRequested(const QString &id);
    void pinToggleRequested(const QString &id);
    void editCommitted(const QString &id, const QString &text);
    void colorRequested(const QString &id, const QString &color); // empty = no color
    void folderRequested(const QString &id, const QString &folderId); // empty = out of any folder
    void newFolderRequested(const QString &id); // create a folder and move this task into it ("" = just create one)
    void newTaskRequested(const QString &folderId); // start typing a new task next to this one

protected:
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void changeEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    void finishEdit(bool save);
    void updateButtons();
    void updateIcons();
    void updateAlignment();

    Task m_task;
    QList<Folder> m_folderChoices;
    QPoint m_pressPos;
    bool m_dragArmed = false;
    bool m_hover = false;
    QCheckBox *m_check;
    QWidget *m_checkHolder;
    QLabel *m_text;
    QLineEdit *m_editor;
    QLabel *m_age;
    QLabel *m_pinMark;
    QStackedWidget *m_right;
    QToolButton *m_editBtn;
    QToolButton *m_pinBtn;
    QToolButton *m_removeBtn;
};

} // namespace Remindr
