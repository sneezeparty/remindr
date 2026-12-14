// SPDX-License-Identifier: MIT
#pragma once

#include "taskstore.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace Remindr {

class App;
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

private:
    Qt::Edges edgesAt(const QPoint &pos) const;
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
