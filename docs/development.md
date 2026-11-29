# Developing PuddleJumper

Building from source, the project's layout, and notes for working on it. The
[README](../README.md) covers installing it; the [user guide](user-guide.md)
covers what it does.

## Requirements

| Component | Version |
| --- | --- |
| Qt | 6.5+ (developed against 6.12), with Qt SVG (`qt6-svg`, `qt6-svg-dev`) |
| CMake | 3.21+ |
| Compiler | C++17 |
| yaml-cpp | 0.7+ (workspace files; `yaml-cpp`, `libyaml-cpp-dev` or `yaml-cpp-devel`) |
| Qt WebEngine | optional, for web tabs (`qt6-webengine`) |

QTermWidget is **vendored** in `third_party/qtermwidget` (2.4.0, with rendering
patches) and built as a static library, so no system qtermwidget package is
needed. Its keyboard layouts and colour schemes are compiled in as Qt
resources. See `third_party/qtermwidget/PUDDLEJUMPER.md` for what differs from
upstream.

The UI's icons are [Lucide](https://lucide.dev) (1.65.0, ISC; see
`icons/lucide/LICENSE`), compiled in and drawn in the palette's text colour, so
they look the same on every desktop and on macOS, whatever the icon theme. To
add one, copy its SVG from `lucide-static` into `icons/lucide/` and use
`appIcon("<name>")`.

The legacy Qt Quick build needs the separate **QMLTermWidget** module instead;
see the project layout section.

## Build and run

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/puddlejumper
```

Environment overrides, handy for testing:

```sh
PUDDLEJUMPER_SHELL=/bin/fish PUDDLEJUMPER_SHELL_ARGS="-l" ./build/puddlejumper
PUDDLEJUMPER_TMUX="tmux -L test" ./build/puddlejumper   # a separate tmux server
```

### Install

```sh
cmake --install build --prefix ~/.local
```

This installs the binary, a `puddlejumper.desktop` entry and the icon, so the app
appears in your launcher. (Installing to `~/.local` also gives xdg-desktop-
portal an app id to match, which silences the startup portal warning you get
when running straight from the build tree.)

### macOS

On macOS the build is an app bundle, `build/PuddleJumper.app` (`open
build/PuddleJumper.app`, or run `build/PuddleJumper.app/Contents/MacOS/PuddleJumper`
to see its output). To build one to hand round:

```sh
packaging/macos/build-app.sh            # dist/PuddleJumper.app and dist/PuddleJumper-<version>-<arch>.dmg
packaging/macos/build-app.sh --no-dmg   # just the app
```

It needs only Apple's command line tools (it offers to install them), not
Xcode, and sets up the rest itself the first time: Miniforge in `~/miniforge3`
and a conda environment with Qt from `packaging/macos/environment.yml`. Then it
builds in release, copies Qt and the other libraries into the app with
`macdeployqt`, checks the app needs nothing outside itself, signs it ad hoc and
makes the disk image (open it and drag PuddleJumper onto Applications).

Things to know:

- **One architecture.** The app is built for the Mac it's built on: an Intel
  Mac (or the VM) makes an x86_64 app, which runs on Apple Silicon through
  Rosetta. For a native Apple Silicon app, build it on one.
- **Web tabs on Apple Silicon only.** conda-forge has Qt WebEngine for Apple
  Silicon and not for Intel, so an Intel Mac's app has no web tabs.
- **Built on GitHub too.** `.github/workflows/macos.yml` builds both apps, and
  their disk images, for each push to `main` and each pull request: they are
  the run's artifacts (Actions → the run → Artifacts).
- **Signed ad hoc, not notarised.** The Mac it was built on runs it as is. On
  another, Gatekeeper refuses a downloaded copy the first time: Control-click
  the app and choose Open, or clear the quarantine with
  `xattr -dr com.apple.quarantine /Applications/PuddleJumper.app`.
- **Opened from the Finder**, an app gets a bare environment. So that shells
  get what Terminal's do, PuddleJumper starts them as login shells (reading
  `/etc/zprofile` and `~/.zprofile`, where Homebrew sets up its `PATH`), sets
  `LANG` from the system's language and region if no locale is set, and
  starts them at home rather than in `/`.

## Project layout

The application is the Qt Widgets build. The original Qt Quick implementation
is kept buildable but is no longer installed.

```
CMakeLists.txt            build definition
src-widgets/main.cpp      QApplication bootstrap, style and icon
src-widgets/mainwindow.*  tabs, workspaces, menus, toolbar, status bar, previews
src-widgets/workspace.*   workspace data and its edit dialog
src-widgets/workspacefile.*  workspace files: smug's YAML, read and written
src-widgets/tmuxworkspace.*  builds a workspace file's tmux session
src-widgets/terminaltab.*  one tab: a tree of panes in splitters
src-widgets/terminalwidget.*  one pane: a QTermWidget plus appearance plumbing
src-widgets/tmuxcontrol.*  tmux control-mode protocol client
src-widgets/tmuxsession.*  a tmux session's windows and panes as tabs and panes
src-widgets/settingsdialog.*  modal settings, four sections
src-widgets/profiles.*    terminal profiles and their persistence
src-widgets/colorscheme.* .colorscheme file read/write (20 roles)
src-widgets/colorschemeeditor.*  scheme editor dialog with live preview
src-widgets/screenshotoverlay.*  drag-to-select region screenshots
src-widgets/thumbnailsidebar.*  left sidebar of tab cards with live previews
src-widgets/settings.*    QSettings-backed configuration
third_party/qtermwidget/  vendored, patched QTermWidget (see PUDDLEJUMPER.md)
data/puddlejumper.desktop    launcher entry
icons/puddlejumper.svg       app icon

qml/, src/                legacy Qt Quick build (optional, see below)
```

### Building the legacy QML version

```sh
cmake -B build -DPUDDLEJUMPER_BUILD_QML=ON
cmake --build build --target puddlejumper-qml
```

It requires the separate QMLTermWidget QML module and is not installed. The two
builds share the same config file, so settings carry across.

## Windows

`packaging/windows/build-app.sh`, run in an [MSYS2](https://www.msys2.org)
UCRT64 shell, installs what it needs with pacman (the compiler, CMake,
Ninja, Qt 6, yaml-cpp and zlib) and builds `dist/PuddleJumper`, a folder
with `PuddleJumper.exe` and every DLL it needs, and a zip of it. It needs
Windows 10 1809 or later, as Qt 6 and the pseudoconsole do.

The vendored qtermwidget has a Pty for Windows (`lib/Pty_win.cpp`) on the
pseudoconsole (ConPTY) API, in place of the Unix one and the KPty classes
under it. The emulation's characters are `char32_t` rather than `wchar_t`,
which is 16 bits wide on Windows, and Windows has its own character widths,
having no `wcwidth()`. Workspace commands run in PowerShell, and the
"New Tab with Profile" menu lists the installed WSL distributions; where
Windows has no tmux on the path, the tmux menu uses WSL's. Web tabs are left
out: Qt WebEngine is built with MSVC only, and this build is MinGW.

## Implementation notes

A few things that cost time and are worth knowing if you extend this:

- **The QML type names are not the C++ names.** The display is `QMLTermWidget`
  (C++ class `Konsole::TerminalDisplay`) and the session is `QMLTermSession`
  (C++ class `KSession`). `TerminalDisplay` / `TerminalSession` do not exist as
  QML types.
- **Do not link `qtermwidget6`** (the Qt Widgets library) alongside the QML
  plugin. The plugin vendors its own copy of the Konsole/KPty sources, so
  linking the Widgets library pulls in a second copy of the same symbols. The
  symptom is ugly: the pane paints its background and cursor but **no text**,
  and the app aborts on exit with `corrupted double-linked list`. Only put the
  plugin's module directory on the import path.
- **Start the shell after the display has a size.** Launching from
  `Component.onCompleted` races layout; the pane can end up showing a bare
  background. `TerminalPane.qml` waits for non-zero width/height.
- **Re-focus the terminal on every tab change.** Keystrokes go to the item
  holding active focus. Changing the current tab takes the old item out of the
  focus chain and leaves focus on the root item, so typing stops working in
  *every* tab. `Main.qml` calls `focusCurrentTab()` whenever the tab index
  changes. The same bug silences the cursor blink, because QMLTermWidget only
  starts its blink timer when the display has focus.
- **Chrome buttons must set `focusPolicy: Qt.NoFocus`.** A `ToolButton` takes
  active focus when clicked, so pressing the gear button silently stole the
  keyboard from the terminal and it stopped responding until you switched
  tabs. `activeFocusOnTab: false` is *not* enough — it only affects tab
  navigation, not mouse focus. The drawer also returns focus to the terminal
  when it closes, since the sliders and combos legitimately hold focus while
  in use.
- **Reassign `var` array models instead of mutating them.** `tabModel.push()`
  emits no change signal, so the tab strip and pane `Repeater` never update.
- **`history` is scrollback, not the visible screen** — it stays empty until
  lines scroll off the top.
- `currentDir` and `hasActiveProcess` have no `NOTIFY` signal, so the status bar
  polls them once a second.

## Qt gotchas worth knowing

- `QtObject` has no default property, so a `SystemPalette` cannot be declared
  inside a plain `QtObject` singleton. `Theme.qml` is an invisible
  `Item` for that reason.
- `QQuickStyle` exposes no import-path query API, so detecting whether
  `org.kde.desktop` is installed means probing `QML2_IMPORT_PATH` plus
  `QLibraryInfo::QmlImportsPath` for `org/kde/desktop/qmldir`.
- `QLibraryInfo` enumerates `QmlImportsPath`, not `QmlImports`.
- Window position is set by assigning `x`/`y`; there is no `setPosition()`.
- **`ComboBox` crashes `org.kde.desktop`.** `qqc2-desktop-style` 6.31.0
  segfaults as soon as a `ComboBox` is instantiated — reproduced in a bare
  probe app with `QQuickStyle::setStyle("org.kde.desktop")` and a single
  `ComboBox` in a `ColumnLayout`, independent of the Qt *widget* theme.
  `Fusion`, `Basic` and `org.kde.union` are all unaffected. The app therefore
  selects Union rather than `org.kde.desktop`; if you override the style with
  `PUDDLEJUMPER_QUICK_STYLE=org.kde.desktop` the settings drawer will crash.
