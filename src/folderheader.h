// SPDX-License-Identifier: MIT
#pragma once

#include "taskstore.h"

#include <QFrame>

#include <functional>

class QLabel;
class QLineEdit;
class QMenu;
class QToolButton;

namespace Remindr {

// The clickable header of a folder in the task list: arrow, name, count, and a "+" shown on hover.
// Click (or Space/Enter) expands or collapses it; F2 or the right-click menu renames it.
class FolderHeader : public QFrame
{
    Q_OBJECT
public:
    FolderHeader(const Folder &folder, int openCount, int staleCount, bool canMoveUp, bool canMoveDown, QWidget *parent = nullptr);
    QString folderId() const { return m_folder.id; }
    bool isCollapsed() const { return m_folder.collapsed; }
    void startRename();
    bool isRenaming() const;
    void setDropHighlight(bool on);
    QMenu *createContextMenu(); // public for tests

    static constexpr const char *FolderIdProperty = "remindrFolderId";

Q_SIGNALS:
    void toggleRequested(const QString &id);
    void addHereRequested(const QString &id);
    void newFolderRequested();
    void colorRequested(const QString &id, const QString &color); // empty = no color
    void renameCommitted(const QString &id, const QString &name);
    void moveRequested(const QString &id, int delta);
    void deleteRequested(const QString &id);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void changeEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void finishRename(bool save);
    void updateIcons();
    void emitLater(std::function<void()> f);

    Folder m_folder;
    bool m_canMoveUp;
    bool m_canMoveDown;
    bool m_hover = false;
    bool m_pressed = false;
    bool m_dropHighlight = false;
    QLabel *m_arrow;
    QLabel *m_name;
    QLineEdit *m_editor;
    QLabel *m_count;
    QToolButton *m_addBtn;
};

} // namespace Remindr
