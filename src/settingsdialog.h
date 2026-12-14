// SPDX-License-Identifier: MIT
#pragma once

#include <QDialog>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;
class QWidget;

namespace Remindr {

class App;

// Changes apply immediately; there is no OK/Cancel.
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(App *app, QWidget *parent);

private:
    QWidget *buildGeneral();
    QWidget *buildWindow();
    QWidget *buildShortcut();
    QWidget *buildSharing();
    QWidget *buildFiles();
    void populateApps();
    void updateShortcutInfo();
    void updateFilesInfo();
    void updateTopEnabled();
    void commit();

    App *m_app;
    QComboBox *m_sort;
    QComboBox *m_age;
    QComboBox *m_appearance;
    QCheckBox *m_keepRunning;
    QCheckBox *m_autostart;
    QButtonGroup *m_top;
    QRadioButton *m_topChosen;
    QWidget *m_appsBox;
    QListWidget *m_apps;
    QLabel *m_shortcutStatus;
    QLabel *m_shortcutHelp;
    QPushButton *m_shortcutConfigure;
    QLabel *m_folder;
    QLabel *m_filesError;
    QComboBox *m_formats;
};

} // namespace Remindr
