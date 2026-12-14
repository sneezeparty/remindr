// SPDX-License-Identifier: MIT
#include "settingsdialog.h"
#include "app.h"
#include "appinfo.h"
#include "globalshortcut.h"
#include "settings.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

namespace Remindr {

static QLabel *note(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setTextFormat(Qt::RichText);
    l->setOpenExternalLinks(false);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QPalette p = l->palette();
    QColor c = p.color(QPalette::WindowText);
    c.setAlphaF(0.75);
    p.setColor(QPalette::WindowText, c);
    l->setPalette(p);
    return l;
}

SettingsDialog::SettingsDialog(App *app, QWidget *parent)
    : QDialog(parent)
    , m_app(app)
{
    setWindowTitle(tr("Remindr Settings"));
    auto *lay = new QVBoxLayout(this);
    auto *tabs = new QTabWidget(this);
    tabs->addTab(buildGeneral(), tr("General"));
    tabs->addTab(buildWindow(), tr("Window"));
    tabs->addTab(buildShortcut(), tr("Shortcut"));
    tabs->addTab(buildSharing(), tr("Screen Sharing"));
    tabs->addTab(buildFiles(), tr("Saved Files"));
    lay->addWidget(tabs);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    lay->addWidget(buttons);
    resize(520, 500);
}

void SettingsDialog::commit()
{
    m_app->settings()->commit();
    m_app->applySettings();
}

QWidget *SettingsDialog::buildGeneral()
{
    Settings *s = m_app->settings();
    auto *w = new QWidget;
    auto *form = new QFormLayout(w);

    m_sort = new QComboBox(w);
    m_sort->addItems({tr("Oldest first"), tr("Newest first")});
    m_sort->setCurrentIndex(s->sortOrder == SortOrder::NewestFirst ? 1 : 0);
    connect(m_sort, &QComboBox::currentIndexChanged, this, [this, s](int i) {
        s->sortOrder = i == 1 ? SortOrder::NewestFirst : SortOrder::OldestFirst;
        commit();
    });
    form->addRow(tr("Sort tasks:"), m_sort);

    m_age = new QComboBox(w);
    m_age->addItems({tr("Days open (e.g. “3d”)"), tr("Date and time added"), tr("Both")});
    m_age->setCurrentIndex(int(s->ageDisplay));
    connect(m_age, &QComboBox::currentIndexChanged, this, [this, s](int i) {
        s->ageDisplay = AgeDisplay(i);
        commit();
    });
    form->addRow(tr("Show task age:"), m_age);
    form->addRow(QString(), note(tr("Pinned tasks always stay above the rest. Tasks open for %1 days or more turn orange.").arg(StaleAfterDays), w));

    m_appearance = new QComboBox(w);
    m_appearance->addItems({tr("System"), tr("Light"), tr("Dark")});
    m_appearance->setCurrentIndex(int(s->appearance));
    connect(m_appearance, &QComboBox::currentIndexChanged, this, [this, s](int i) {
        s->appearance = Appearance(i);
        commit();
    });
    form->addRow(tr("Appearance:"), m_appearance);
    form->addRow(QString(), note(tr("“System” follows your KDE color scheme (or the desktop's light/dark preference) and updates live."), w));
    return w;
}

QWidget *SettingsDialog::buildWindow()
{
    Settings *s = m_app->settings();
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);

    m_keepRunning = new QCheckBox(tr("Close button keeps Remindr running"), w);
    m_keepRunning->setChecked(s->closeKeepsRunning);
    connect(m_keepRunning, &QCheckBox::toggled, this, [this, s](bool on) {
        s->closeKeepsRunning = on;
        commit();
    });
    lay->addWidget(m_keepRunning);
    lay->addWidget(note(tr("When on, closing hides the window and Remindr stays in the system tray. Ctrl+Q always quits."), w));

    m_autostart = new QCheckBox(tr("Launch at login"), w);
    m_autostart->setChecked(s->launchAtLogin);
    connect(m_autostart, &QCheckBox::toggled, this, [this](bool on) {
        m_app->setLaunchAtLogin(on);
    });
    lay->addWidget(m_autostart);

    auto *topBox = new QGroupBox(tr("Stay on top"), w);
    auto *tl = new QVBoxLayout(topBox);
    m_top = new QButtonGroup(this);
    auto *all = new QRadioButton(tr("Above all apps"), topBox);
    m_topChosen = new QRadioButton(tr("Only above chosen apps"), topBox);
    auto *never = new QRadioButton(tr("Never"), topBox);
    m_top->addButton(all, int(StayOnTop::AboveAll));
    m_top->addButton(m_topChosen, int(StayOnTop::ChosenApps));
    m_top->addButton(never, int(StayOnTop::Never));
    tl->addWidget(all);
    tl->addWidget(m_topChosen);

    m_appsBox = new QWidget(topBox);
    auto *al = new QVBoxLayout(m_appsBox);
    al->setContentsMargins(24, 0, 0, 0);
    al->addWidget(note(tr("Remindr floats while one of these apps is the active window. "
                          "Only app IDs are read, never window titles, contents, or keystrokes."),
                       m_appsBox));
    m_apps = new QListWidget(m_appsBox);
    m_apps->setMinimumHeight(110);
    connect(m_apps, &QListWidget::itemChanged, this, [this, s](QListWidgetItem *item) {
        const QString id = item->data(Qt::UserRole).toString();
        if (item->checkState() == Qt::Checked) {
            if (!s->chosenApps.contains(id))
                s->chosenApps.append(id);
        } else {
            s->chosenApps.removeAll(id);
        }
        s->commit(); // ShouldFloat reads the list live; no script reload needed
    });
    al->addWidget(m_apps);
    auto *refresh = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), tr("Refresh"), m_appsBox);
    refresh->setToolTip(tr("List the apps that are running now"));
    connect(refresh, &QPushButton::clicked, m_app, &App::refreshRunningApps);
    auto *rl = new QHBoxLayout;
    rl->addStretch(1);
    rl->addWidget(refresh);
    al->addLayout(rl);
    tl->addWidget(m_appsBox);
    tl->addWidget(never);

    if (auto *b = m_top->button(int(s->stayOnTop)))
        b->setChecked(true);
    connect(m_top, &QButtonGroup::idClicked, this, [this, s](int id) {
        s->stayOnTop = StayOnTop(id);
        commit();
        updateTopEnabled();
    });

    switch (m_app->topSupport()) {
    case App::TopSupport::KWinScript:
        break;
    case App::TopSupport::X11:
        tl->addWidget(note(tr("Using X11 window hints (_NET_WM_STATE_ABOVE)."), topBox));
        break;
    case App::TopSupport::None:
        m_topChosen->setVisible(false);
        m_appsBox->setVisible(false);
        topBox->setEnabled(false);
        lay->addWidget(note(tr("<b>Not available here.</b> On Wayland, apps can't keep themselves on top or see which app is active. "
                               "Remindr does this through a small KWin script, so it needs KDE Plasma. "
                               "Without Plasma, use your compositor's window rules to keep “Remindr” above other windows."),
                            w));
        break;
    }
    lay->addWidget(topBox);
    lay->addStretch(1);

    connect(m_app, &App::runningAppsChanged, this, &SettingsDialog::populateApps);
    populateApps();
    updateTopEnabled();
    if (m_app->runningApps().isEmpty())
        m_app->refreshRunningApps();
    return w;
}

void SettingsDialog::updateTopEnabled()
{
    m_appsBox->setEnabled(m_topChosen->isChecked());
}

void SettingsDialog::populateApps()
{
    const Settings *s = m_app->settings();
    QStringList ids = m_app->runningApps();
    for (const QString &c : s->chosenApps)
        if (!ids.contains(c, Qt::CaseInsensitive))
            ids.append(c);
    QList<AppInfo::Info> infos;
    for (const QString &id : std::as_const(ids))
        infos.append(AppInfo::lookup(id));
    std::sort(infos.begin(), infos.end(), [](const AppInfo::Info &a, const AppInfo::Info &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    const QSignalBlocker block(m_apps);
    m_apps->clear();
    for (const AppInfo::Info &info : std::as_const(infos)) {
        auto *item = new QListWidgetItem(info.icon, info.name, m_apps);
        item->setData(Qt::UserRole, info.id);
        item->setToolTip(info.id);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool running = m_app->runningApps().contains(info.id, Qt::CaseInsensitive);
        if (!running)
            item->setText(tr("%1 (not running)").arg(info.name));
        item->setCheckState(s->chosenApps.contains(info.id, Qt::CaseInsensitive) ? Qt::Checked : Qt::Unchecked);
    }
}

QWidget *SettingsDialog::buildShortcut()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->addWidget(new QLabel(tr("<b>Show/hide Remindr from any app:</b> Ctrl+Alt+Shift+R"), w));
    m_shortcutStatus = note(QString(), w);
    lay->addWidget(m_shortcutStatus);
    m_shortcutConfigure = new QPushButton(QIcon::fromTheme(QStringLiteral("preferences-desktop-keyboard-shortcut")), tr("Change Shortcut…"), w);
    connect(m_shortcutConfigure, &QPushButton::clicked, this, [this] {
        if (m_app->shortcut()->canConfigure()) {
            m_app->shortcut()->configure();
        } else if (!isFlatpak()) {
            QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_keys")});
        }
    });
    auto *bl = new QHBoxLayout;
    bl->addWidget(m_shortcutConfigure);
    bl->addStretch(1);
    lay->addLayout(bl);
    m_shortcutHelp = note(QString(), w);
    lay->addWidget(m_shortcutHelp);
    lay->addStretch(1);
    connect(m_app->shortcut(), &GlobalShortcut::backendChanged, this, &SettingsDialog::updateShortcutInfo);
    updateShortcutInfo();
    return w;
}

void SettingsDialog::updateShortcutInfo()
{
    GlobalShortcut *sc = m_app->shortcut();
    m_shortcutStatus->setText(sc->statusText());
    const QString cmd = isFlatpak() ? QStringLiteral("flatpak run local.remindr.tasks --toggle") : QStringLiteral("remindr --toggle");
    const bool kdeSettings = !isFlatpak() && !QStandardPaths::findExecutable(QStringLiteral("systemsettings")).isEmpty();
    switch (sc->backend()) {
    case GlobalShortcut::Backend::Portal:
    case GlobalShortcut::Backend::KGlobalAccel:
        m_shortcutConfigure->setVisible(sc->canConfigure() || kdeSettings);
        m_shortcutHelp->setText(tr("You can see and rebind it in System Settings → Keyboard → Shortcuts, under “Remindr”."));
        break;
    case GlobalShortcut::Backend::Pending:
        m_shortcutConfigure->setVisible(false);
        m_shortcutHelp->clear();
        break;
    case GlobalShortcut::Backend::Unavailable:
        m_shortcutConfigure->setVisible(false);
        m_shortcutHelp->setText(tr("To get the same behavior, add a custom keyboard shortcut in your desktop's settings that runs:"
                                   "<pre>%1</pre>"
                                   "Remindr only runs once; that command tells the running copy to show or hide its window.")
                                    .arg(cmd.toHtmlEscaped()));
        break;
    }
}

QWidget *SettingsDialog::buildSharing()
{
    Settings *s = m_app->settings();
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    if (m_app->captureExclusionSupported()) {
        auto *cb = new QCheckBox(tr("Hide Remindr from screenshots and screen sharing"), w);
        cb->setChecked(s->hideFromCapture);
        connect(cb, &QCheckBox::toggled, this, [this, s](bool on) {
            s->hideFromCapture = on;
            commit();
        });
        lay->addWidget(cb);
        lay->addWidget(note(tr("Uses KWin's “Hide from Screenshots and Screen Recordings” window option (Plasma 6.6 or newer). "
                               "When you share your whole screen, Remindr is left out of the stream, and Spectacle screenshots leave it out too. "
                               "You still see it on your own screen."
                               "<br><br>This works only on KDE Plasma. Apps that capture the screen another way (for example X11 apps "
                               "grabbing the screen directly) can still see it."),
                            w));
    } else {
        lay->addWidget(new QLabel(tr("<b>Not possible on this desktop.</b>"), w));
        lay->addWidget(note(tr("On Linux, screen sharing goes through PipeWire and the desktop portal, and there is no standard way for an app "
                               "to leave itself out of a full-screen share."
                               "<br><br>Before sharing your whole screen, press <b>Ctrl+Alt+Shift+R</b> to hide Remindr. "
                               "Or share a single window instead; that never includes Remindr."
                               "<br><br>On KDE Plasma 6.6 or newer, Remindr can hide itself from screen sharing using a KWin option."),
                            w));
    }
    lay->addStretch(1);
    return w;
}

QWidget *SettingsDialog::buildFiles()
{
    Settings *s = m_app->settings();
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->addWidget(note(tr("Remindr keeps one file up to date automatically, with no save prompts. "
                           "It lists open tasks first, then history grouped by the day each task was completed or removed. "
                           "Updates go one way: edits made to the file are overwritten."),
                        w));
    auto *form = new QFormLayout;
    m_folder = new QLabel(w);
    m_folder->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_folder->setWordWrap(true);
    form->addRow(tr("Folder:"), m_folder);
    auto *bl = new QHBoxLayout;
    auto *change = new QPushButton(QIcon::fromTheme(QStringLiteral("folder")), tr("Change Folder…"), w);
    connect(change, &QPushButton::clicked, this, [this] {
        m_app->chooseExportFolder(this);
        updateFilesInfo();
    });
    auto *reset = new QPushButton(tr("Use Default"), w);
    connect(reset, &QPushButton::clicked, this, [this, s] {
        s->exportFolder.clear();
        commit();
        updateFilesInfo();
    });
    auto *open = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")), tr("Open"), w);
    connect(open, &QPushButton::clicked, m_app, &App::openExportFolder);
    bl->addWidget(change);
    bl->addWidget(reset);
    bl->addWidget(open);
    bl->addStretch(1);
    form->addRow(QString(), bl);

    m_formats = new QComboBox(w);
    m_formats->addItem(tr("Remindr.md (Markdown, Obsidian-friendly)"), int(ExportFormats::Markdown));
    m_formats->addItem(tr("Remindr.docx (LibreOffice, OnlyOffice, Word, Google Drive)"), int(ExportFormats::Docx));
    m_formats->addItem(tr("Both"), int(ExportFormats::Both));
    m_formats->setCurrentIndex(m_formats->findData(int(s->exportFormats)));
    connect(m_formats, &QComboBox::currentIndexChanged, this, [this, s](int i) {
        s->exportFormats = ExportFormats(m_formats->itemData(i).toInt());
        commit();
    });
    form->addRow(tr("Format:"), m_formats);
    lay->addLayout(form);

    m_filesError = note(QString(), w);
    lay->addWidget(m_filesError);
    lay->addWidget(note(tr("App data: %1 (previous version kept as tasks.json.bak)").arg(Paths::tasksFile().toHtmlEscaped()), w));
    lay->addStretch(1);
    connect(m_app, &App::exportStatusChanged, this, &SettingsDialog::updateFilesInfo);
    updateFilesInfo();
    return w;
}

void SettingsDialog::updateFilesInfo()
{
    const Settings *s = m_app->settings();
    m_folder->setText(s->effectiveExportFolder() + (s->exportFolder.isEmpty() ? tr(" (default)") : QString()));
    const QString err = m_app->lastExportError();
    m_filesError->setVisible(!err.isEmpty());
    m_filesError->setText(tr("<b>Couldn't write the saved files:</b> %1<br>Remindr will try again on the next change.").arg(err.toHtmlEscaped()));
}

} // namespace Remindr
