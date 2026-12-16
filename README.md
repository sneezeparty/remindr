# Remindr for Linux

A small task window that stays visible while you work. Type a task and press Enter. Check it off when it's done, or click the X when it's no longer needed. Tasks stay in the window until you do one of those, so nothing quietly expires.

This is the Linux version of Remindr (the original is for macOS and Windows), built for **KDE Plasma 6 on Wayland**, Bazzite and other Fedora Atomic systems in particular. It is a native Qt 6 / KDE Frameworks app, installed as a Flatpak, with no network access and no root.

## Download and install

1. Download **`remindr.flatpak`** from the [latest release](https://github.com/sneezeparty/remindr/releases/latest).
2. Open it. On KDE it opens in Discover; click **Install**. Or, from a terminal:

   ```bash
   flatpak install --user remindr.flatpak
   ```

3. Start **Remindr** from your app menu, or run `flatpak run local.remindr.tasks`.

This works on any Linux with Flatpak, no sudo needed. The KDE runtime it needs (`org.kde.Platform//6.11`) comes from Flathub automatically if you don't already have it. Everything works best on KDE Plasma 6; see [Linux-specific differences](#linux-specific-differences) for other desktops.

To update, download the new release and install it the same way. To remove it: `flatpak uninstall --user local.remindr.tasks` (your tasks and saved files are kept).

## Features

| | |
|---|---|
| **Add** | Type in the field, press Enter. |
| **Complete / Remove** | Checkbox completes; the X (on hover) removes. An Undo bar appears for a few seconds; **Ctrl+Z** also undoes (repeatedly, newest first). |
| **Edit** | Double-click the task text or click the pencil. **Enter** saves, **Esc** cancels. |
| **Pin** | The pin keeps a task at the top. Pinned tasks always stay above unpinned ones. |
| **Color** | Right-click a task and pick one of 8 colors (red, orange, yellow, green, teal, blue, purple, pink). The task gets a tint and a stripe on its left. **No Color** removes it. The same menu also has Edit, Pin and Remove. Colors show only in the window, not in the saved files. |
| **Folders** | Group tasks into collapsible folders. Type a name ending in a colon, like `Groceries:`, and press Enter to create a folder (or pick the existing one with that name); the tasks you type next go into it until you press Esc. You can also right-click anywhere in the window and choose **New Folder**, use the menu (Ctrl+Shift+N), or use a task's **Move to Folder → New Folder…**. Right-clicking also offers **New Task**; inside a folder, the task goes into that folder. Click a folder's header to expand or collapse it; Remindr remembers which are open. Move tasks by dragging them onto a folder (or out of it), or with **Move to Folder**. The **+** on a folder's header makes the input add new tasks into that folder until you press Esc. Right-click a folder to give it one of the same 8 colors as tasks (its header is tinted, with a matching line down the left of its tasks), rename it (or press F2), move it up or down, or delete it. Deleting a folder moves its tasks out of it, and you can undo that. Tasks outside folders stay at the top. The header's count turns orange if a task in it has been open for 3 days or more. |
| **Sort** | Settings → General → oldest first (default) or newest first. Applies within the pinned and unpinned groups. |
| **Task age** | `3d` (default), the date and time added, or both. After **3 days** the label turns orange. |
| **Appearance** | System, Light or Dark. *System* follows your KDE color scheme (or the freedesktop `color-scheme` portal setting on other desktops) and updates live. |
| **Window** | Frameless; drag the top bar to move, drag any edge or corner to resize. Size and position are remembered (see [Wayland notes](#linux-specific-differences)). |
| **Tray** | With *Close button keeps Remindr running* (default on), closing hides the window and Remindr stays in the Plasma system tray. Click the tray icon to show/hide; its menu has Show/Hide, Settings and Quit. **Ctrl+Q** quits. With the setting off, closing quits. |
| **Launch at login** | Off by default; Settings → Window. |
| **Stay on top** | Above all apps (default) · Only above chosen apps · Never. |
| **Global shortcut** | **Ctrl+Alt+Shift+R** shows/hides Remindr from any app. Rebind it in System Settings → Keyboard → Shortcuts → Remindr. |
| **Hide from screen sharing** | On Plasma 6.6+, Remindr can leave itself out of screen shares and screenshots (see below). |
| **Saved files** | `Remindr.md` and/or `Remindr.docx`, rewritten on every change. |

Other keys: **Ctrl+N** focuses the input field, **Ctrl+,** opens Settings.

## Linux-specific differences

### Stay on top (Wayland)
Wayland doesn't let an app keep itself above other windows or see which window is active. On Plasma, Remindr writes a small **KWin script** and loads it over D-Bus (`org.kde.KWin /Scripting`). The script:

- sets `keepAbove` on Remindr's window ("Above all apps" / "Never");
- for "Only above chosen apps", watches `workspace.windowActivated` and sends **only the active window's app ID** (`desktopFileName` / `resourceClass`) to Remindr over D-Bus. Remindr answers whether to float, and the script sets `keepAbove` to match;
- reports the list of running app IDs for the Settings list (Refresh reloads the script);
- restores Remindr's saved window position, since Wayland clients can't place themselves.

The script is generated into `…/local.remindr.tasks/kwin/remindr-kwin.js` and unloaded when Remindr quits. You can read it; it's short.

**Not on Plasma?** "Only above chosen apps" is hidden and Settings explains why. On a Wayland compositor without KWin, use the compositor's own window rules for "Remindr". On an **X11 session** without KWin, Remindr falls back to EWMH (`_NET_WM_STATE_ABOVE` + `_NET_ACTIVE_WINDOW`, reading only `WM_CLASS`).

### Screen sharing
On Windows, Remindr hides itself from screen shares. On Linux, screen sharing goes through PipeWire and xdg-desktop-portal, and **there is no standard way for an app to leave its own window out of a full-screen share.**

**KWin does have one, though.** Since Plasma 6.6, every window has an `excludeFromCapture` property, the same thing as the window menu's *More Actions → Hide from Screenshots and Screen Recordings*. KWin's screencast plugin (used for portal monitor shares) and its screenshot plugin both skip windows that have it set. Remindr's KWin script sets it on Remindr's windows when you turn on **Settings → Screen Sharing → Hide Remindr from screenshots and screen sharing**. You still see Remindr on your own screen.

Limits: this only works on Plasma 6.6+. On other desktops Settings explains the limitation and suggests either pressing **Ctrl+Alt+Shift+R** before sharing your whole screen, or sharing a single window, which never includes Remindr.

### Global shortcut
1. **GlobalShortcuts portal** (`org.freedesktop.portal.GlobalShortcuts`), always tried first. On Plasma it shows up in System Settings → Shortcuts, where you can rebind it. The first time, Plasma may ask you to confirm the shortcut.
2. **KGlobalAccel** over D-Bus, used if the portal isn't available or fails. It also appears in System Settings → Shortcuts.
3. Neither available: Settings tells you to bind a custom shortcut to `remindr --toggle` (or `flatpak run local.remindr.tasks --toggle`).

Remindr is **single-instance**: a second launch hands its arguments to the running copy over D-Bus (`local.remindr.tasks` at `/Remindr`) and exits. `remindr --toggle | --show | --hide | --settings | --quit` all work this way.

### Translucency
On KWin, the window background is translucent with blur behind it. KDE Frameworks `KWindowEffects` uses the `ext-background-effect-v1` protocol (KWin dropped the older `org_kde_kwin_blur` in Plasma 6.7). If the compositor doesn't offer blur, for example because the **Blur** desktop effect is turned off, Remindr draws an opaque themed background instead.

### Launch at login
- Flatpak: the XDG **Background portal** (`RequestBackground` with `autostart`).
- Native: `~/.config/autostart/local.remindr.tasks.desktop`. When running from a distrobox the entry starts Remindr through `distrobox enter`.

## Build and install from source (Bazzite / Fedora Atomic, no sudo)

```bash
git clone https://github.com/sneezeparty/remindr.git && cd remindr
./install.sh            # builds the Flatpak and installs it for your user
```

The first run downloads `org.flatpak.Builder` and `org.kde.Sdk//6.11` (about 1–2 GB, user installation). Remindr then appears in the app menu. The launcher and icon are exported to `~/.local/share/flatpak/exports/share/`, and the script also puts a `remindr` command in `~/.local/bin`.

- `./install.sh --bundle` also writes `remindr.flatpak`, a single file you can copy to another machine and install with `flatpak install --user remindr.flatpak`.
- `./install.sh --uninstall` removes the app. Your tasks and settings are kept.

### Flatpak permissions

| Permission | Why |
|---|---|
| `--socket=wayland`, `--socket=fallback-x11`, `--share=ipc` | Display. |
| `--talk-name=org.kde.KWin` | Load Remindr's KWin script (stay on top, screen-share exclusion, position restore). |
| `--talk-name=org.kde.StatusNotifierWatcher` | Tray icon. |
| `--talk-name=org.kde.kglobalaccel` | Fallback for the global shortcut if the portal isn't available. |
| `--filesystem=xdg-documents/Remindr:create` | Default folder for the saved files. Other folders are granted through the file chooser portal. |

There is **no** network permission. Owning `local.remindr.tasks` on the session bus is implicit for a Flatpak's own app ID. KWin calling back into that name (for "Only above chosen apps") works through the Flatpak D-Bus proxy without extra permissions.

## Build from source (in a distrobox)

Nothing is installed on the host. Create the dev container and install build dependencies:

```bash
distrobox create --name remindr-dev --image registry.fedoraproject.org/fedora-toolbox:45
distrobox enter remindr-dev -- sudo dnf install -y \
    cmake ninja-build gcc-c++ extra-cmake-modules \
    qt6-qtbase-devel qt6-qtwayland-devel \
    kf6-kwindowsystem-devel kf6-kstatusnotifieritem-devel kf6-kglobalaccel-devel kf6-karchive-devel \
    plasma-integration breeze-icon-theme plasma-breeze-qt6 dbus-daemon appstream
```

(`./tools/setup-distrobox.sh` does the same. The `sudo` is the container's own passwordless sudo, not the host's.)

Build and run the tests:

```bash
./tools/build.sh                      # cmake + ninja + ctest inside remindr-dev
distrobox enter remindr-dev -- ./build/bin/remindr
```

The container's Qt is usually newer than the host's, so a container-built binary doesn't run directly on the host. Use the Flatpak, or `./install.sh --distrobox`, which installs a launcher that starts Remindr through the container.

The build script unsets `LD_LIBRARY_PATH` / `QT_PLUGIN_PATH` so host-side Qt plugin overlays can't leak into the container build or run.

### Tests

`ctest` runs:

- **test_core**: task logic. Sorting with pins in both orders, age labels and the 3-day stale threshold (with boundary cases), undo of complete/remove (including undo after an edit), history grouping by local day, JSON schema and round-trip, `.bak` creation and recovery from a corrupt `tasks.json`, Markdown output, `.docx` structure/escaping/well-formed XML, atomic writes, and failure handling for unwritable folders.
- **test_ui**: drives the real window offscreen on a private D-Bus session. Covers typing + Enter, completing via the checkbox → Undo bar → Ctrl+Z, remove → Undo button, edit with Enter and cancel with Esc, pinning, hover actions, the Settings degradation without KWin, close-to-tray, Light/Dark palettes, the launch-at-login file, and the saved files.

## Where things are

| | Native / distrobox | Flatpak |
|---|---|---|
| Tasks | `~/.local/share/local.remindr.tasks/tasks.json` (+ `tasks.json.bak`) | `~/.var/app/local.remindr.tasks/data/local.remindr.tasks/tasks.json` |
| Settings | `~/.config/local.remindr.tasks/settings.ini` | `~/.var/app/local.remindr.tasks/config/local.remindr.tasks/settings.ini` |
| KWin script | `…/local.remindr.tasks/kwin/remindr-kwin.js` (data dir) | same, under `~/.var/app/…/data` |
| Saved files | `$(xdg-user-dir DOCUMENTS)/Remindr/` by default | same |
| Login item | `~/.config/autostart/local.remindr.tasks.desktop` | managed by the Background portal |

(Paths follow `$XDG_DATA_HOME` / `$XDG_CONFIG_HOME`; inside a Flatpak those point into `~/.var/app/<id>`.)

### Saved files
Remindr keeps one ongoing file up to date, with no save prompts. **Settings → Saved Files**:

- **Change Folder…** opens the file chooser portal, so you can pick, for example, a folder inside an Obsidian vault.
- **Format**: `Remindr.md` (Obsidian-friendly checklists), `Remindr.docx` (LibreOffice, OnlyOffice, Word, Google Drive), or **both** (default).

The file lists **open tasks first** (pinned first, in your sort order; tasks in folders under a heading per folder), then **History** grouped by the day each task was completed or removed, newest day first (a task that was in a folder shows its folder name in parentheses). Updates go one way: Remindr rewrites the file on every change, so edits made in the file are overwritten. Writes are atomic (temp file + rename). If a write fails, Remindr keeps running, shows the error in Settings, and tries again on the next change.

Markdown looks like:

```markdown
## Open tasks

- [ ] 📌 Review PR #42 before standup — added 2026-12-13 09:12
- [ ] Send invoice to Acme — added 2026-12-08 10:40

## History

### 2026-12-12 (Saturday)

- [x] Book flights — completed 16:05
- [-] ~~Dropped idea~~ — removed 11:20
```

### tasks.json schema

```json
{
  "version": 2,
  "folders": [
    { "id": "0b7d3c52-91e4-4f0e-8a5e-3c2f6d1e9b40", "name": "Work", "collapsed": false, "color": "blue" }
  ],
  "tasks": [
    {
      "id": "6f1c2b1e-4c1a-4a7e-9a0b-2f0d4f5a9c11",
      "text": "Send invoice to Acme",
      "createdAt": "2026-12-08T10:40:00.000Z",
      "completedAt": null,
      "removedAt": null,
      "pinned": false,
      "color": "blue",
      "folderId": "0b7d3c52-91e4-4f0e-8a5e-3c2f6d1e9b40",
      "status": "open"
    }
  ]
}
```

| Field | Type | Notes |
|---|---|---|
| `id` | string | UUID. |
| `text` | string | Single line, whitespace collapsed. |
| `createdAt` | string | ISO 8601 UTC with milliseconds. |
| `completedAt` | string \| null | Set when `status` is `completed`. |
| `removedAt` | string \| null | Set when `status` is `removed`. |
| `pinned` | bool | |
| `folderId` | string \| null | The `id` of the folder the task is in, or `null`. A missing folder loads as `null`. |
| `color` | string \| null | One of `red`, `orange`, `yellow`, `green`, `teal`, `blue`, `purple`, `pink`, or `null` for none. Missing or unknown values load as none. |
| `status` | `"open"` \| `"completed"` \| `"removed"` | If missing, it's derived from the timestamps. |

`folders` is in display order; each has an `id` (UUID), a `name`, `collapsed`, and `color` (one of the task color names, or `null`). Version 1 files (no folders) load unchanged, and the loader also accepts a bare array of task objects. Completed and removed tasks are kept as history. Before each save, the previous file is copied to `tasks.json.bak`; if `tasks.json` is unreadable, Remindr loads the backup.

## Privacy

- **No network.** Remindr makes no network connections, and the Flatpak has no network permission.
- **App names only.** For "Only above chosen apps", Remindr learns **only app IDs** (desktop file name / window class) of the active and running windows, through its KWin script. It **never reads window titles, window contents, or keystrokes.** Shortcuts arrive as a single "activated" event from the portal or KGlobalAccel.
- No root or sudo to build, install or run.

## D-Bus interface

`local.remindr.tasks`, object `/Remindr`, interface `local.remindr.tasks`:

| Method | |
|---|---|
| `Toggle()`, `Show()`, `Hide()`, `Quit()` | Window control. |
| `Command(as args)` | Used by a second launch. |
| `Status() → s` | Diagnostics, e.g. `sandbox=flatpak platform=wayland stayOnTop=kwin-script shortcut=portal trigger=Ctrl+Alt+Shift+R`. |
| `ShouldFloat(s resourceClass, s desktopFileName) → b`, `SavedPosition() → s`, `ReportGeometry(dddd)`, `ReportRunningApps(s)` | Used by the KWin script. |

```bash
busctl --user call local.remindr.tasks /Remindr local.remindr.tasks Status
```

## Project layout

```
src/core/        task model, JSON, Markdown/.docx export (no GUI; unit tested)
src/             app controller, window, settings dialog, KWin bridge, portals, tray
resources/       KWin script template, icon
data/            .desktop and AppStream metainfo
flatpak/         Flatpak manifest
tests/           test_core (logic) and test_ui (offscreen widget tests)
tools/           build.sh, setup-distrobox.sh
install.sh       user-level installer (Flatpak or distrobox), --uninstall
```
