# PuddleJumper

A modern terminal built on **Qt Widgets** and
**[QTermWidget](https://github.com/lxqt/qtermwidget)**.

Tabs and split panes, native tmux integration (tmux windows as tabs, panes as
panes), live colour-scheme switching, a monospace font picker, font zoom,
working scrollback, cursor shape, a thumbnail sidebar with live previews, and a
keyboard-driven UI — with the terminal emulation itself (VT102/xterm, Unicode,
256-colour, key bindings) handled by QTermWidget's Konsole-derived engine.

The UI chrome follows the platform's widget style, so it looks native on
Plasma, GNOME, macOS and Windows alike; `--style Fusion` forces a consistent
look instead.

PuddleJumper was called superterm. The first time it runs it takes over
superterm's settings, workspaces and colour schemes (leaving them where they
were), and it still reads `.superterm.yml` project files and the former
`SUPERTERM_*` environment variables wherever their `PUDDLEJUMPER_*` names
are unset.

## Screenshots

The window chrome, toolbar, tab strip, status bar, and a live zsh prompt:

```
┌──────────────────────────────────────────────────────────┐
│  ⊞▾  ⊠ │ ⧉  ▤  ⌕ │ ⊖ 13 pt ⊕ │ ◧                      ⚙  │
├──────────────────────────────────────────────────────────┤
│  Terminal  ✕                                             │
├──────────────────────────────────────────────────────────┤
│  ~/projects/puddlejumper  on  main ?5        at 02:19:38 PM │
│  ❯                                                       │
│                                                          │
├──────────────────────────────────────────────────────────┤
│ /home/april/projects/puddlejumper        Solarized    13pt  │
└──────────────────────────────────────────────────────────┘
```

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

## Settings

Settings live in a centered modal (`Ctrl+,` or the toolbar's settings button),
with four sections:

| Section | Options |
| --- | --- |
| Appearance | **Colours:** scheme (and its editor), background opacity · **Font:** family, size (8–32pt in 0.5pt steps), line spacing, margin · **Rendering:** bright colours in bold, italic, antialiasing, own box drawing, bidirectional text |
| Terminal | **Cursor:** shape, blinking · **Scrollback:** lines kept, scrollbar position · **Input:** confirm multi-line paste, trim trailing newlines, Ctrl+S notice |
| Tabs & Window | **Tabs:** layout · **Watch a Terminal:** activity, silence (with idle time) · **Quitting:** warn while programs are running, reopen workspaces and tabs at startup, start programs again that said how |
| Profiles | create, duplicate, rename, delete and edit terminal profiles, and choose which one New Tab opens |

Every page uses the same structure, titled groups whose label column is the
same width throughout, so fields don't shift when switching sections. Only
fixed-pitch font families are offered, since the terminal cell grid depends on
them. Changes apply to open tabs immediately, scrollback depth included.

`appearance/lineSpacing` is shared with the QML build. `QTermWidget` itself has
no setter for it, but its display does, and the vendored copy makes that
reachable, so the key now works here too.

Persistence uses `QSettings`:

| Platform | Location |
| --- | --- |
| Linux | `~/.config/puddlejumper/puddlejumper.conf` |
| macOS | `~/Library/Preferences/com.puddlejumper.puddlejumper.plist` |

Stored keys:

```ini
[appearance]
colorScheme=Nord
fontFamily=Hack
fontSize=18
opacity=0.9
minimumContrast=3
blinkingCursor=true
boldIntense=true
italic=true
antialias=true
drawLineChars=true
lineSpacing=0
tabLayout=thumbnails
sidebarCompact=true
sidebarGroupBy=host
paneCards=true
quietFocus=true
cursorShape=0
terminalMargin=4
paddingFollowsApp=true
paneGap=8
bidi=true
opacity=1

[scrolling]
scrollback=5000
scrollbarPosition=right
flowControlWarning=true
confirmCloseWithRunningProcesses=true
monitorActivity=false
monitorSilence=false
silenceTimeout=10
tintBlockedTabs=true
floatBlockedTabs=true

[input]
confirmMultilinePaste=true
trimPastedTrailingNewlines=false

[window]
x=100
y=80
width=1100
height=700
maximized=false
```

Appearance changes are written as they happen; window geometry is saved when
the window closes. Delete the file to return to defaults.

### Tab names

Tab labels follow the terminal session title, which comes from the standard
**OSC 0 / OSC 2** escape sequences (`ESC ] 0 ; title BEL`). Set one and the tab
and window title update immediately:

```sh
printf '\033]2;my build\007'
```

Shells commonly do this already, so with a configured prompt your tabs often
name themselves. Titles are not persisted; a tab reverts to `Terminal` on
restart until its shell sets one again. An empty title is ignored rather than
blanking the label.

Titles arrive via `QTermWidget::titleChanged`.

### Quitting with programs running

Closing the window (or the Quit action, `Ctrl+Shift+Q`) checks whether any
terminal has a **foreground program** and, if so, asks first:

> A program is still running in one terminal.
> Quitting will terminate micro (micro notes.md). Any unsaved work will be lost.
>
> [Quit Anyway] [Cancel]

**Cancel is the default button and the Escape action**, so a stray Enter or Esc
does nothing destructive.

Detection uses the pty's foreground process group (`tcgetpgrp`, surfaced as
`QTermWidget::getForegroundProcessId()`). It is compared against the *shell's own
process group*, not its PID: equal means the shell is reading the terminal, i.e.
an idle prompt (or one with only background jobs), and no warning is shown.
Different means a foreground program owns the tty and would be killed. The
program name comes from `/proc/<pid>/comm`.

Consequences worth knowing:

- A window full of idle shells never prompts. Only a genuinely running
  foreground program (an editor, a build, `ssh`) triggers it.
- Background jobs (`cmd &`) do not trigger it — they are not in the foreground
  process group, and quitting a terminal does not kill them.
- A program that has exited but whose shell has not yet reaped it can, very
  briefly, look busy.

Turn it off with **Warn before quitting with programs running**
(`scrolling/confirmCloseWithRunningProcesses`). The check is skipped entirely when
the setting is off, so quitting is instantaneous.

(The paragraph below describes the legacy Qt Quick build, where the tab model
was also the pane model. It is kept because the reasoning is easy to repeat:
see `docs/qtwidgets-port.md`.)

Titles are held in a `ListModel`, not a plain array, and that is load-bearing:
the terminal panes live in a `Repeater` keyed on the tab model, so replacing
the model destroys and rebuilds every pane — killing the running shells.
Because most prompts set a title on every prompt, an array-based model tore
down the terminal as soon as you ran any command. `setTabTitle()` uses
`ListModel.setProperty()`, which emits `dataChanged` and leaves the panes
alone.

### Tab layouts

Two tab presentations, switchable with the toolbar's sidebar button or View >
Thumbnail Sidebar (`Ctrl+Shift+B`), in the settings dialog, or by setting
`appearance/tabLayout`:

- **thumbnails** — a left sidebar of cards, each with a live preview of that
  terminal (the default). Cards are compact by default, a small preview with
  the title and details beside it; **Settings → Tabs & Window** turns that off
  for full-width previews.
- **standard** — tabs along the top.

Both are puddlejumper's own, not the platform's tab bar, so they look the same on
every desktop and on macOS: cards in the terminal scheme's colours, the current
one tinted and outlined in the system accent colour. Drag to reorder,
middle-click or ✕ to close, right-click for the tab menu; double-click the
empty end of the top strip for a new tab. When the top strip runs out of room
the widest tabs narrow first, down to a minimum; past that it scrolls (wheel or
trackpad), fades out at an edge with tabs beyond it, and shows a ⌄ list of all
tabs beside New Tab.

Each card shows a live preview of the tab, its title, and a second line saying
what it is: the program running (when it isn't just the shell), the directory,
and how many panes, or for tmux and Rex the active pane's title. An icon before
the title says what kind of tab it is (a local terminal, tmux, Rex, VNC, RDP or
the web), as it does in the tab bar, and a badge on the preview says where: the
tmux or Rex session, or the host. A dot marks a tab that has had output you
haven't seen.

- **Click** a card to switch to it; **drag** cards to reorder the tabs (the tab
  bar follows, and the other way round); **middle-click**, or the ✕ that
  appears on hover, closes it. Right-click for **Rename…**, **Close Tab**,
  **Close Other Tabs** and **New Tab**. **New Tab** is also at the foot of the
  list.
- **View > Group Sidebar By** (also on the sidebar's right-click menu, and
  in settings as *Group cards by*) puts the cards under a header per **session**
  (each tmux or Rex session, local tabs together, a remote desktop or web host
  each), per **host** (this computer, or the machine a tmux, Rex, VNC, RDP or
  web tab is on; the default), or per **kind of tab**. Groups come in the order of their
  first tab and the tab order itself doesn't change; a card dragged within its
  group moves its tab. Click a header to collapse its group. The headers are
  left out while every tab is in one group.
- **File > Rename Tab…** names a tab in either layout. Leave it empty to follow
  the terminal's title again; on a tmux tab it renames the tmux window.
- **The sidebar's width** is set by dragging its edge and is remembered; cards
  and previews scale with it, keeping the terminal area's shape. Dragging it into
  the window edge hides it (as `Ctrl+Shift+B` does), and double-clicking the edge
  resets the width.
- **Colours come from the terminal scheme**: the sidebar is the current tab's
  background lifted slightly, so it reads as part of the terminal.

Previews are drawn from each pane's screen contents — the emulator's character
image — not grabbed from the widget (patch 8 in
`third_party/qtermwidget/PUDDLEJUMPER.md`). A hidden `QTabWidget` page never
paints, so grabbing it gives nothing; drawing from the screen works for hidden
tabs as well as the visible one, with no need to bring them to the front. A
split tab previews as its arrangement of panes. Every 250 ms, the tabs that have
had output since their last preview are redrawn (about 2 ms for a full screen);
idle tabs cost nothing.

### Box-drawing, block and Powerline characters

Some characters are painted as **geometry** sized to the cell rather than taken
from the font, so they stay grid-aligned and join their neighbours at any point
size. A font's glyphs for these are sized to its own ascent and descent, not to
the whole-pixel cell, which leaves hairline gaps at many sizes.

- **Block elements** (U+2580–U+259F: `▀▄█▌▐░▒▓▖▗▘▙▚▛▜▝▞▟` …) and **Powerline
  separators** (U+E0B0–U+E0BF) are always drawn this way. This is a patch to
  the vendored QTermWidget.
- **Box drawing** (U+2500–U+257F) is drawn this way when
  `QTermWidget::setDrawLineChars()` is on (Konsole calls this "use own line
  drawing characters"). The **Scrolling → line-drawing** setting toggles it. It
  defaults to on because that is also the library's own default; turn it off to
  use the font's glyphs instead. (Before this was exposed the app called
  `setDrawLineChars(true)` on a display that was already `true`, which was a
  no-op.)

The practical consequence: line and block art looks right regardless of your
font size. Symbols wider than a cell (often from a fallback font) are no longer
clipped to the cell; a glyph whose advance is two cells wide is centred on its
one cell instead.

### Watching a terminal for activity or silence

Settings → Scrolling has a small "Watch a terminal" group. Both options mark a
non-current tab with the same `●` dot that output already uses, clearing when
you select the tab — so they are a cue, not a popup.

- **Output arrives** — mark the tab the first time output appears. The
  counterpart to the existing busy marker, useful when you're waiting on
  something in a background tab and want to know the moment it stirs.
- **Output stops** — mark the tab when it has been quiet for the configured
  number of seconds (default 10). The classic "build finished" / "test suite
  is done" cue: start the command, switch away, and the dot tells you when it
  has gone idle.

Both live on top of QTermWidget's `setMonitorActivity()` / `setMonitorSilence()`
/ `setSilenceTimeout()` and are off by default, since in an interactive shell
where you're typing, "no output for N seconds" is the normal case rather than
a signal.

## The System colour scheme

**System**, first in every colour scheme list, isn't a file: it's made from
the desktop's palette (its base, text and accent colours) and made again when
the desktop's colours change, light to dark or a new accent. The eight ANSI
colours keep their hues (the nearest one leans a little towards the accent)
but are made light or dark enough to read on the background: at least 4.5:1
for the colours, 3:1 for their bright variants and for the grey of comments,
and 7:1 for the text. Black on a dark desktop (white on a light one) stays a
shade off the background, as TUIs use it for bars. **Edit…** on it makes a copy
you can change.

## Bundled colour schemes and minimum contrast

Besides qtermwidget's own schemes, PuddleJumper bundles Catppuccin (Mocha,
Macchiato, Frappé, Latte), Gruvbox Dark and Light, Tokyo Night and Tokyo Night
Day, Dracula, One Dark and One Light, Rosé Pine and Rosé Pine Dawn, Kanagawa
Wave, Everforest Dark and Light, GitHub Dark and Light, and Selenized Dark and
Light. Each file says where its colours came from and under which licence. The
light qtermwidget schemes (Black on White, Black on Light Yellow, Black on
Random Light) had the dark-background ANSI colours; their colours are darkened
to read at 4.5:1 and the bright ones at 3:1, keeping their hues.

**Minimum contrast** (Settings → Colours → Readability: Off, 3:1 or 4.5:1;
`appearance/minimumContrast`, 3 by default) applies to every scheme, your own
included: a colour that reads below it against the background is made lighter
(on a dark background) or darker (on a light one), keeping its hue, so
Solarized's bright black (the background's own colour) or Linux's blue (1.8:1
on black) can be read. It covers the text and its bold form, the six colours
and their bright forms, and bright black; black on a dark background and white
on a light one are left, as programs fill bars with them. The scheme cards show
the colours you get. The terminal loads a copy of the scheme with those colours
changed (in the cache's `color-schemes/`, named `_contrast_…`, removed at
startup); the scheme itself, and the editor, keep the original colours. Off
shows every scheme as its authors made it.

## Importing colour schemes

**Import** (Settings → Colours, next to **Edit…**) brings in a theme from
another terminal as one of your own schemes: from any file, from Ghostty's
themes folder (`~/.config/ghostty/themes`, else Ghostty's own), or from
Konsole's (`~/.local/share/konsole`, else the system's), whichever are there.
Dropping a file on the schemes does the same. A preview shows it first, with
what didn't come across, and a name no scheme has yet (`seoul256-dark`, or
`seoul256-dark 2` when that's taken). Once imported it is chosen, and it is
yours to edit like any you made; minimum contrast applies to it as to the rest.

- **Ghostty themes** (`background = #3a3a3a`, `palette = 1=#d68787`): the
  background and text, palette 0–7 as the colours and 8–15 as their bright
  forms, `bold-color` as the bold text colour (else bold is the text colour, as
  in Ghostty). Colours as Ghostty takes them: `#rrggbb`, `rrggbb`, `#rgb` or an
  X11 name. Cursor and selection colours aren't kept (a scheme here has none),
  nor palette entries above 15 or settings other than colours; the preview
  says which.
- **Konsole colour schemes** (`.colorscheme`, the format PuddleJumper's own
  schemes are in) are kept as they are, `Bold=` and the like included. One
  without its bold text or bold background colour gets the text's or the
  background's (else bold text is black); colours it leaves out are Konsole's
  defaults, and the preview says which.

A file with no colours in it is refused, and nothing is saved.

## Colour scheme editor

**Settings → Colours** shows every scheme as a card in its own colours (its
background, a line of text, and its sixteen colours); click one to use it.
**Edit…** (or a double-click on a card) opens an editor with a live
preview and all 20 colours a Konsole-format scheme defines:

| Group | Roles |
| --- | --- |
| Text and background | `Foreground`, `Background` |
| ANSI colours | `Color0`–`Color7` (black, red, green, yellow, blue, magenta, cyan, white) |
| ANSI colours (bright) | `Color0Intense`–`Color7Intense` |
| — | `ForegroundIntense`, `BackgroundIntense` (used for bold text) |

The last two are easy to miss, since the "intense" set looks like it should be
only the eight ANSI colours: leaving them out makes bold text render black.

**Your own schemes are edited in place; built-in ones are copied.** The editor
seeds itself from the selected scheme's colours and decides from where that
scheme came:

- a scheme **you** saved (`~/.local/share/puddlejumper/color-schemes/`) opens under
  its own name and saving updates it — so adjusting the background of a theme
  you built does not spawn `<name> copy`
- a **built-in** scheme opens as `<scheme> copy`, so a bundled preset can never
  be overwritten

Renaming the copy in either mode saves under the new name instead. **Reset
Colours** re-reads the original seed.

Saved schemes land in:

```
~/.local/share/puddlejumper/color-schemes/<name>.colorscheme
```

That directory is registered with qtermwidget at startup, so your schemes appear
alongside the bundled ones everywhere a colour scheme is chosen — including the
profile editor.

### File format

The editor writes the standard Konsole `.colorscheme` INI file, which you can
also hand-edit:

```ini
[General]
Description=Nord
Opacity=1
Wallpaper=

[Background]
Color=46,52,64
Transparent=false
```

Two details in that format are worth knowing, because both fail *silently*:

- **Colours must be written unquoted** as `r,g,b`. qtermwidget's parser rejects
  the quoted form and falls back to black, so the editor writes the file
  directly rather than through `QSettings` — which would see a comma value and
  emit `Color="46,52,64"`.
- **`[General]` is QSettings' implicit root group**, so its keys land at top
  level. Reading it via `beginGroup("General")` yields nothing; qtermwidget
  itself does this, which is why a scheme's description reads as empty. Only
  the description is affected, so it is harmless — the editor reads the file
  with its own parser and shows it correctly.

qtermwidget caches its scheme list the first time it is asked, and it keys
loaded schemes by file *basename*. Three consequences are handled in the code:
every scheme dropdown is built from `ColorSchemeFile::allSchemeNames()`, which
merges in the user scheme directory — the library's own list alone silently
omits custom schemes; the dropdowns are rebuilt by hand after a save; and
schemes are applied **by full path**. Applying a name the process has not loaded
silently falls back to the *default* scheme rather than reporting an error.

### Why editing in place writes a temporary file

The basename keying has a further consequence: a scheme already loaded **cannot
be reloaded**. `loadColorScheme()` discards a freshly parsed scheme whose name is
known and `findColorScheme()` keeps returning the cached instance, so re-saving
`MyTheme` would leave every open terminal showing the *old* colours until
restart.

To make an in-place edit take effect immediately, the editor applies a copy of
the scheme under a throwaway name (`_live_<timestamp>_<n>.colorscheme`), which
the cache has not seen. That is transparent:

- the temporary file is deleted as soon as it is superseded, and any left behind
  by a crash is cleaned up at startup
- it never appears in a scheme dropdown
- the config keeps storing your real scheme name, so the next launch resolves
  back to `MyTheme`
- the status bar shows the real name, not the throwaway one

## Profiles

A **profile** is a named bundle of per-terminal overrides: a colour scheme, a
font, a shell program and its arguments, and a start directory. Profiles let
one window hold, say, a themed "Dev" tab running `fish -l` next to a plain
default tab.

There is always exactly one **default** profile, and that is what `New Tab`
(`Ctrl+Shift+T`) opens. To open a tab with a different profile, use
**File → New Tab with Profile** and pick one from the list.

Profiles are managed in **Settings → Profiles**: a list on the left with add,
duplicate and delete buttons under it, and a form on the right. The default
profile is starred in the list. To make another profile the default, tick
**Open new tabs with this profile** on it.

### Inheritance

Every field is independent, and an unset field **inherits the global setting**:

| Field left at *Inherit* | Follows |
| --- | --- |
| Colour scheme | the Colours page |
| Font / font size | the Appearance page |
| Shell program | the login shell (`$SHELL`) |
| Shell arguments | none |
| Start directory | the home directory |

The distinction matters at runtime. Changing the global font size re-applies
the appearance to every tab, and only the fields a profile actually overrides
stay put — so a "themed" profile keeps its colour scheme while still tracking
your global font size. Resolution happens on every apply, not once at creation.

### What profiles deliberately do *not* do

- **They do not restart a running shell.** Editing a profile's shell program
  updates the appearance of open tabs immediately, but their shells keep
  running; the new program takes effect on the next tab opened with that
  profile. Relaunching would throw away whatever is in the tab.
- **Deleting a profile does not affect open tabs.** They keep the settings they
  resolved with, and are not silently reassigned to the default.
- **The default profile cannot be deleted** — it is what `New Tab` opens. It can
  be renamed and given overrides like any other, and the default can be moved
  to another profile.

`PUDDLEJUMPER_SHELL` still wins over a profile's shell program, since it is an
explicit per-run instruction:

```sh
PUDDLEJUMPER_SHELL=/bin/fish puddlejumper   # every new tab uses fish
```

Config layout, under `[profiles]`:

```ini
[profiles]
order=5a907420, 844949ed
default=5a907420
5a907420\name=Default
844949ed\name=Dev
844949ed\colorScheme=Nord
844949ed\fontSize=18
844949ed\shellProgram=/usr/bin/fish
844949ed\shellArgs=-l
844949ed\workingDirectory=/home/me/work
```

Only fields that are actually set are written, so an inheriting profile stays
short and a later global change still reaches it. Profile ids are stable across
renames, which is what lets open tabs keep pointing at them.

## Toolbar

A toolbar under the menu bar carries the common actions: the workspace
switcher at the far left, then new tab (the arrow
beside it opens the profile list), close tab, split right and split down, copy,
paste, find, screenshot
(the arrow offers the whole terminal), zoom out and
in, the thumbnail sidebar toggle, and settings at the far end. The current font
size sits between the zoom buttons; click it to reset the zoom.

The buttons are the same actions as the menus, so each tooltip shows its
shortcut. Icons come from the desktop icon theme, with a few alternative names
per action because Breeze and Adwaita name some differently. If the theme has
none of them, the button shows its name instead. **View → Show Toolbar** (or
right-clicking the toolbar) hides it, and its visibility and position are kept
between sessions.

## Workspaces

A workspace is a named group of tabs, such as one per project. The window
shows one workspace at a time: switching hides the other workspaces' tabs,
with their programs still running, and brings back that workspace's tabs as
you left them.

The **Workspace** menu, the button at the left of the toolbar, and (once
there is more than one) the header above the sidebar cards all list the
workspaces. From any of them you can also choose **New Workspace…**,
**Edit Workspace…** and **Close Workspace**. **Next** and **Previous
Workspace** are `Ctrl+Shift+PgDown` and `Ctrl+Shift+PgUp`.

- **Name, folder and colour.** New tabs in a workspace start in its folder
  (splits still start where the shell beside them is). Choosing a folder
  offers its name as the workspace's. The colour is a dot beside the name, to
  tell workspaces apart at a glance.
- **Unseen output.** Output in a workspace that isn't shown puts a dot after
  its name in the list, and after the current workspace's name on the
  toolbar, so you can tell something happened elsewhere. The tab's card keeps
  its own mark until you look at it.
- **Moving tabs.** A card's (or tab's) right-click menu has **Move to
  Workspace**, including to a new one. A tmux session lives in one workspace,
  so moving a tmux tab moves all of its session's tabs. New windows of that
  session open in its workspace, even while another is shown.
- **Closing.** Closing a workspace closes its tabs, after warning if
  programs are running there. Its tmux sessions are detached rather than
  ended. The last workspace can't be closed.

**Reopening.** At the next start, puddlejumper reopens the workspaces and tabs
that were open when it quit: each tab's split layout, every pane's directory
and profile, and tab names you gave. Each pane gets a fresh shell where the
old one was, and a program that said how to start it again comes back in it
(see [Program resume](#program-resume)). tmux sessions on this machine that
are still running are reattached in their workspaces; sessions over ssh
aren't. Rex sessions are attached again too, including any that were still
waiting for their server (below); if the server isn't there yet, their tabs
wait for it under the same name. **Settings → Tabs & Window → Reopen
workspaces and tabs at startup** turns this off.

**A Rex server going away.** If the connection to a Rex server drops (it
restarts, the network goes), the session's tabs stay. Each shows the last
screen under a notice saying what happened, and it reconnects on its own:
after 1, 2, 4, 8 and 15 seconds, then every 30 seconds, ten tries in about
three minutes. Then it waits for **Reconnect**. Once back, it attaches to the
same session (atlantis and Rex both keep sessions over a restart) and the
panes pick up where the server is. **Close Tabs** stops showing the session
and leaves it on the server. A session the server no longer has closes its
tabs.

**Focus follows the server.** A Rex session has one active window and, in
each window, one focused pane, shared by every client attached to it, as in
Rex's own app. When another client or a script changes them (`atlantis window
focus 2`, `rex focus <block>`, `session.focus_window` or `session.focus_block`
from `init.lua`), PuddleJumper shows that tab, switching to its workspace, and
makes that pane active. If PuddleJumper isn't the active window, it asks for
attention rather than raising itself. Switching tabs or panes in PuddleJumper
changes them on the server in turn.

### Workspace files

A workspace can also be described in a file, which says what to open and
what to run, so a project's whole setup comes up in one go. The format is
[smug](https://github.com/ivaaaan/smug)'s, so existing smug files work as
they are, with a few additions of puddlejumper's own that smug ignores.

```yaml
session: blog                  # the workspace's name
root: ~/src/blog               # where everything starts
colour: "#4a8fe0"              # puddlejumper: the workspace's colour
backend: tmux                  # puddlejumper: run as a tmux session (see below)
env:
  NODE_ENV: development        # set in every pane
before_start:                  # run first; a failure stops the opening
  - docker compose up -d
stop:                          # run when the workspace is closed
  - docker compose stop
windows:
  - name: code                 # each window is a tab
    layout: main-vertical      # tmux's layouts, or a tmux layout string
    commands: [nvim]           # typed into the first pane's shell
    panes:
      - root: web              # relative to the window's root
        commands: [npm run dev]
      - commands: [git status]
  - name: tests
    split: down                # puddlejumper: nested splits with sizes
    sizes: [70, 30]
    panes:
      - commands: [npm test -- --watch]
      - split: right
        panes: [{}, {commands: [htop], exec: true}]
  - name: logs
    manual: true               # listed under Start Window, not opened
    commands: [docker compose logs -f]
```

**Workspace → Open Workspace** lists the files in
`~/.config/puddlejumper/workspaces/` and smug's `~/.config/smug/`, and has
**Open File…** for any other. Opening one creates a workspace with its
windows as tabs; if it's already open, it's switched to instead.

- **Commands** are typed into each pane's shell, as smug does. When one
  finishes, the shell is still there and the command is in its history.
  `exec: true` runs them in place of the shell instead, so the pane closes
  when they end. `sendkeys_timeout` (milliseconds) spaces them out.
- **Layouts**: tmux's `even-horizontal` (the default, as in smug),
  `even-vertical`, `main-vertical`, `main-horizontal` (and their
  `-mirrored` forms) and `tiled`, or a layout string as `tmux list-windows`
  prints it. Or a nested `split: right|down` with `sizes` and `panes`, for any
  arrangement.
- **Variables**: `$name` and `${name}` are filled in from the environment,
  as in smug. puddlejumper asks for any that aren't set, in place of smug's
  `name=value` arguments, and remembers the answers for that workspace.
  Names the file sets under `env:` are left for the shell, so they read what
  the panes were given.
- **Profiles**: `profile:` (at the top, or on a window or pane) names a
  profile to use instead of the default.
- **Environment**: `SMUG_SESSION` and `SMUG_SESSION_CONFIG_PATH` are set as
  in smug, and `PUDDLEJUMPER_WORKSPACE` too.
- **Start Window** lists the `manual: true` windows not yet open.
- **Edit Workspace File** opens the file in `$VISUAL` or `$EDITOR` (or nano)
  in a new tab. **Save Workspace As…** writes any workspace as a file: each
  tab's layout and directories, and as commands, what each pane is running
  now. It's shown for checking first. For a workspace opened from a file, the
  file's other settings and its unopened manual windows are kept as written.
- **Trust.** A file outside those two directories, from a project or a
  download, runs commands. The first time it's opened, and whenever it
  changes, puddlejumper lists the commands and asks first.

**Running in tmux.** With `backend: tmux`, a workspace file runs as a tmux
session named after it, as smug does, so its programs keep running when
puddlejumper closes. Files in smug's directory, or named `.smug.yml`, use tmux
unless they say `backend: local`; puddlejumper's own files default to local
shells.

- **Opening** builds the session with tmux's command line (windows, splits at
  the file's sizes, `env`, commands), then attaches to it in control mode, so
  its windows are tabs as with any tmux session. If the session already
  exists, it's attached to as it is and `before_start` doesn't run again.
- **Start Window** opens a manual window in the session.
- **Close Workspace** offers **Detach** (the default), which leaves the
  session running to open again later, or **Stop Workspace**, which runs the
  file's `stop` commands and ends the session, like `smug stop`.
- **Save Workspace As…** includes tmux tabs, with each pane's directory and
  running command taken from tmux, and writes `backend: tmux`.
- tmux spreads a resize evenly across panes rather than in proportion, so the
  session is built at the size puddlejumper will show it, to keep the sizes the
  file gives.

### Project folders

A project can keep its workspace file with its code, as `.puddlejumper.yml` or
smug's `.smug.yml` (or `.yaml`), so everyone working on it gets the same
setup.

- **Workspace → Open Folder…** opens a folder's file if it has one.
  Otherwise it makes a workspace for the folder, named after it and starting
  there, or switches to the one already open.
- When the shell is in a project with a file whose workspace isn't open
  (in that folder or one above it, short of your home folder), the status bar
  says so, with a link to open it.
- In a project's file, `root` is taken from the file's folder: left out, it's
  the folder itself, as running smug there would take it.
- A project's file is someone else's, so it always goes through the trust
  prompt the first time and whenever it changes.

From the command line, `puddlejumper <workspace>` opens one at launch: a
folder, a workspace file, or the name of a file in the workspace directories
(as `smug start <name>` does).

## Split panes

A tab can hold several terminals side by side or stacked. **View → Split
Right** (`Ctrl+Shift+E`) and **Split Down** (`Ctrl+Shift+O`), also on the
toolbar and the right-click menu, put a new terminal beside the current one,
with the same profile and starting in the directory the current shell is in.
Splits nest, and the handles between panes can be dragged.

The pane with keyboard focus is framed in the highlight colour; it is what
copy, paste, find, screenshots and the status bar refer to. Click a pane to
focus it, or cycle with **Next Pane** (`Ctrl+Shift+N`) and **Previous Pane**
(`Ctrl+Shift+M`). **Close Pane** (`Ctrl+Shift+X`) closes one, and so does its
shell exiting; closing the last pane closes the tab. The quit warning checks
every pane, not just the visible one, and a split tab's thumbnail shows the
whole arrangement.

## tmux

The **tmux** menu attaches to tmux sessions in **control mode**, the way
iTerm2 does: each tmux window becomes a tab and each pane a pane, drawn by
puddlejumper rather than by tmux. So scrollback, search, copy, screenshots,
thumbnails and the font all work natively, while the programs live in tmux.
Detach, or quit puddlejumper, and they keep running; attach again (from here or
any tmux client) and everything is where it was, history included.

The menu lists this machine's sessions (choosing one attaches), plus:

- **New Session…** creates one (or attaches, if the name exists).
- **Connect to Host…** does the same on another machine over ssh. ssh has to
  log in without a password prompt (a key or an agent), since there is no
  terminal to type one into.
- **Detach** closes the session's tabs here and leaves it running.

In a tmux tab, the usual actions are carried out by tmux: New Tab creates a
tmux window, Split Right/Down split the pane, Close Pane and Close Tab kill the
pane or window, and dragging a split handle resizes the pane. Closing the
session's last window would end the session, so puddlejumper asks first and
offers to detach instead (the default). Switching tabs
or panes switches tmux's current window and pane too, so another client sees
the same. **File → New Tab with Profile** still opens a local tab. tmux's own
prefix key isn't involved: keys go straight to the program in the pane.

How it works:

- puddlejumper runs `tmux -C` over plain pipes and speaks its line protocol:
  replies to commands, plus notifications such as `%output`,
  `%layout-change` and `%window-add`. Pane output is fed straight into a
  terminal that has no process of its own; keystrokes go back with
  `send-keys -H`.
- tmux decides the layout in character cells. puddlejumper tells tmux how many
  cells fit (`refresh-client -C`) and sizes every pane and split handle to
  whole cells, so each pane shows exactly the grid tmux gave it. The margin is
  inside each pane, as in a local tab, and counted in its size; tmux panes
  have no scrollbar (scrolling back works with the wheel and keys). Rex tabs
  are laid out the same way.
- On attaching, each pane's history and screen come from `capture-pane`, and
  a full-screen program (an editor, a pager) is put back on the alternate
  screen.
- With tmux 3.2 or later, flow control is on: if puddlejumper falls behind a
  flood of output, tmux pauses that pane, and puddlejumper redraws it from a
  capture when it catches up.
- Both of tmux's layout formats are understood: the classic one in
  `%layout-change`, and the JSON one tmux 3.8 uses in format variables.

Tested against tmux 3.8. Connecting over ssh uses the same code path but has
only been tried locally.

## Program status

A program can say what it is doing — working, waiting on you, done,
failed — and why, with the [Program Status Protocol (OSC
7501)](https://www.superlogical.com/rex/docs/build/program-status). Claude
Code does (since 2.1.295), and a shell script can:

```sh
status() { printf '\e]7501;state=%s:msg=%s\e\\' "$1" "$(printf '%s' "$2" | base64 | tr -d '\n')"; }
status working "Building"; make; status done "Built"
```

The tab's card shows it on its preview — amber for **Needs approval**,
**Question** or **Needs sign-in**, red for **Failed**, green for **Done**,
**Working** with a progress bar — and the tab strip as a dot in that colour;
the status bar adds the message for the tab on screen, and the card's tooltip
the program's name. Of a split tab's panes, the one most in need shows.

While you aren't looking at the tab (another tab, another workspace, another
window in front), needing you, finishing and failing bring a desktop
notification (at most one a tab every five seconds); clicking it shows the
tab, and it goes away once you have. Needing you also flashes the taskbar
(bounces the Dock). **Settings → Scrolling → Watch a Terminal → Programs**
turns notifications off.

The bell on the toolbar counts the tabs that need you, in every workspace:
waiting on you, failed, or done and not yet looked at. Its menu lists them,
waiting first and the longest waiting first, with what each said and for how
long; **File → Next Tab Needing You** (Ctrl+Shift+J) goes to each in turn.

The Programs settings also have two options, on by default, for tabs waiting on you: tint
them amber, and move them to the front of the tabs until answered, then back
where they were. The tab you're looking at stays put, and so does one you have
dragged since it moved.

A program's working and waiting go once it has gone (exited, or the shell is
back at its prompt); done and failed stay until you press a key in the pane.
It works in tmux tabs too, sent plainly or through tmux's passthrough
(`ESC P tmux; …`), and ConEmu's progress (OSC 9;4) shows as working until a
program reports with OSC 7501 itself.

## Program resume

A program can tell the terminal how to start it again where it left off,
with the [Program Resume Protocol (OSC
7577)](https://www.superlogical.com/rex/docs/build/program-resume). When
puddlejumper reopens its tabs, a local pane whose program did that runs it
again, in the same directory, once the pane's shell is ready. Quit the
program and you're at that shell.

Each local pane's shell gets its own `OSC7577_TOKEN`, and a report counts
only when it is signed with it and comes from a process in that pane. Claude
Code doesn't report for itself; its `SessionStart` hook from `atlantis skill
setup` (or Rex's, from `rex skill setup`) does, as `claude --resume
<session>` with the flags it was started with. Rex tabs resume on the server
instead (atlantis and Rex both do).

**Rules decide what runs**, as Rex's `resume.trust` settings do. The
built-in ones trust Claude Code (`claude --resume <uuid>`, keeping the flags
that shape a session, such as `--model`, and dropping ones such as
`--continue`; a `claude -p` run isn't resumed), Codex (`codex resume
<uuid>`) and OpenCode (`opencode --session <id>`). The command that runs is
the rule's: the command part the program reported, then the flags the rule
keeps from the process's own command line. The process has to be the
program itself (`node /path/to/claude` counts), with nothing but shells
between it and the pane's shell. Change the rules in
`~/.config/puddlejumper/resume-rules.json`, a list of Rex's `rex.set` calls
as `[key, value]` pairs, applied in order:

```json
[
  ["resume.trust.claude.dir", "~/code"],
  ["resume.trust.claude.flags.--dangerously-skip-permissions", false],
  ["resume.trust.codex", false],
  ["resume.trust.nvim", {"command": ["nvim", "-S",
                         {"under": "~/.local/state/nvim/sessions"}]}],
  ["resume.trust.lazygit", {"command": ["lazygit"], "dir": "~/code"}]
]
```

`{"match": "uuid"}`, `{"match": "id"}` and `{"under": dir}` stand for
`rex.match.uuid`, `rex.match.id` and `rex.match.under(dir)`; a flag is
`"keep"`, `"drop"`, `false` (not trusted at all) or `{"action": "keep",
"values": 1}` (or `"optional"`, `"many"`), and `["resume.defaults", false]`
turns off the built-in rules. A mistake leaves its rule out, with a warning
in the log; a file that isn't such a list trusts nothing. The rules are
checked when puddlejumper saves its tabs at quit (one no rule trusts isn't
saved) and again at the next start, then read again from the file.

A saved program is started once: if puddlejumper stops before it next saves
its tabs, it isn't started again. **Settings → Tabs & Window → Start
programs again that said how** turns resuming off; it is always off as root.

## Images

Programs can show images in the terminal with [kitty's graphics
protocol](https://sw.kovidgoyal.net/kitty/graphics-protocol/): `kitten icat
picture.png`, image previews in yazi, ranger or lf, image.nvim, timg, chafa
and others that speak it. Images scroll with the text, into the scrollback and
out of it, and can sit under the text as well as over it; `clear` clears them,
and the alternate screen has its own.

Images can come in the escape code itself, or, from programs on the same
machine, in a file or shared memory, which is much faster; as PNG, RGB, RGBA
or palette colours (drawn in the colour scheme's colours, and redrawn when it
changes), compressed or not. Animations play (`kitten icat` shows animated
GIFs), but only while in view. Not supported yet: placing images relative to
others.

A program can name any file to show, so puddlejumper only reads regular
files, nowhere under `/proc`, `/sys` or `/dev`, and answers every failure the
same way, so a program learns nothing about files it couldn't read itself.

In tmux, run `tmux set -g allow-passthrough on` first. Programs then use
**Unicode placeholders**: they send the image through tmux and then print
special characters where it goes, which tmux moves like any other text. This
works both in a terminal running tmux and in **tmux** tabs. One catch in tmux
tabs: tmux doesn't learn the size of a cell in control mode, and assumes 16×32
pixels, so images come out smaller than they would outside it.

The pty reports the window's size in pixels, and `CSI 14 t` and `CSI 16 t` are
answered, so programs can work out how big to make an image.

## Web tabs

A web tab shows a page beside the terminals: the app you are building, in the
same window as the shells building it. **File → New Web Tab…** asks for an
address (`localhost:3000` will do), and `--web <address>` opens one from the
command line. A link to a page on this computer in a terminal's output opens
in a web tab when Ctrl-clicked (Cmd-clicked on a Mac) or chosen with **Open
Link** from the pane's menu; any other link opens in the system's browser.

The tab has back, forward, reload and an address bar (`Ctrl+L`), and
Chromium's developer tools beside the page (`F12`, or the `</>` button). A
page's new windows (a link to `_blank`, `window.open()`) open as tabs of their
own. **Reload After Commands**, in the tab's menu, reloads the page whenever a
command finishes in a terminal of the same workspace — a build, a test run.
Web tabs are saved and reopened with the rest; their cookies and storage are
kept between runs, shared by all of them.

They need Qt WebEngine (`qt6-webengine`), and are left out of a build without
it (`-DPUDDLEJUMPER_WEB=OFF` leaves them out on purpose). The Windows build,
on MinGW, has none: Qt WebEngine is built with MSVC only.

## Taking screenshots

**Edit → Screenshot Region…** (`Ctrl+Shift+S`, or the toolbar's camera button)
freezes the terminal and lets you drag out a rectangle. The selection snaps to
whole character cells, so a capture never shows half a glyph; hold **Shift**
while dragging to select freely to the pixel. A label shows the size in cells
(or pixels) as you drag. **Esc** or a right click cancels, as does switching
tab or resizing the window.

**Edit → Screenshot Terminal** (`Ctrl+Shift+P`) captures the whole visible
screen: the character grid and its margin, without the scrollbar.

Either way the image goes straight to the clipboard, and for ten seconds the
status bar offers **Save…**, which suggests
`~/Pictures/puddlejumper-<date>-<time>.png`. Nothing is written to disk unless you
ask. Both actions are also in the terminal's right-click menu.

Captures are at device resolution, so on a scaled display they come out at the
real pixel size rather than the logical one.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+T` | New tab |
| `Ctrl+Shift+W` | Close tab |
| `Ctrl+Shift+E` / `Ctrl+Shift+O` | Split right / down |
| `Ctrl+Shift+X` | Close pane |
| `Ctrl+Shift+N` / `Ctrl+Shift+M` | Next / previous pane |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |
| `Ctrl+Shift+PgDown` / `Ctrl+Shift+PgUp` | Next / previous workspace |
| `Ctrl+Shift+F` | Find in terminal |
| `Ctrl+Shift+S` | Screenshot a region (drag to select) |
| `Ctrl+Shift+P` | Screenshot the whole terminal |
| `Ctrl+,` | Open settings |
| `Ctrl+=` / `Ctrl+-` | Zoom in / out (0.5pt steps) |
| `Ctrl+0` | Reset zoom |
| `Ctrl+Shift+B` | Toggle thumbnail sidebar |
| `Ctrl+Shift+C` / `Ctrl+Shift+V` | Copy / paste |
| `Ctrl+Shift+Q` | Quit |
| `Ctrl` + mouse wheel | Zoom |
| `Escape` | Close search or settings |

Right-clicking inside a terminal opens a context menu with copy, paste, find,
clear, split, close-pane, screenshot, save-output-to-file, and zoom actions, so those are discoverable without
memorising the shortcuts.

Plain `Ctrl`+letter combinations are deliberately **not** bound to app actions.
A `QAction` shortcut is claimed by the shortcut map before the focused widget —
the terminal — ever sees the key, so binding one would silently break the
program running inside it. `Ctrl+Q` in particular is micro's quit key, and the
shell's XON resume; it used to be `Quit` (via `QKeySequence::Quit`) and killed
PuddleJumper instead of the editor. Quit is now `Ctrl+Shift+Q`.

The plain-`Ctrl` bindings that remain (`Ctrl+Tab`, `Ctrl+,`, `Ctrl+=`/`-`/`0`)
are non-letter keys that produce no control code, so no terminal program wants
them. Anything else uses `Ctrl+Shift`+letter.

**Rex actions.** A Rex server's `init.lua` can add actions and key bindings
that PuddleJumper shows in its palette and performs. `examples/rex/init.lua`
is a starting point: a project launcher, a log beside the shell, run in a
split (and again), git status and pull, an ssh picker, labelling the tab after
the folder and branch, focus mode, and a pane mode (`h` `j` `k` `l`, `Esc`),
all under `Ctrl+Shift+A`. It uses only Rex's own API, so it loads on Rex and
atlantis alike. `examples/rex/events.lua` reacts to events (renaming a window
after its folder as you `cd`, a notification when a command fails). Run it with
`rex do examples/rex/events.lua --all -C PuddleJumper`.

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
## Desktop integration

**Colour scheme.** On a Plasma session the KDE platform theme supplies a
palette to Qt, so the chrome takes the user's actual Plasma colours and follows
live changes — switching Plasma between light and dark restyles the toolbar and
status bar immediately, with no restart. (The tabs take the terminal scheme's
colours instead, and the system accent.)

Worth knowing: this comes from the *platform theme*, not the Qt Quick style.
Fusion reports exactly the same `SystemPalette` values as KDE's own styles, so
the colour scheme is independent of which Quick style is in use.

**Controls style.** On Plasma the app prefers `org.kde.union`, Plasma's own
style (the `union` package), which covers both QtWidgets and QtQuick. Otherwise
it uses Fusion.

`org.kde.desktop` is deliberately *not* used. In `qqc2-desktop-style` 6.31.0 it
segfaults the moment a `ComboBox` is instantiated, and since Fusion already
yields the identical palette it would buy nothing but risk. To force a style:

```sh
PUDDLEJUMPER_QUICK_STYLE=Fusion ./build/puddlejumper    # or Basic, Material, ...
PUDDLEJUMPER_SHOWSTYLE=1 ./build/puddlejumper           # log the choice
```

The terminal itself always paints its own colour scheme (Solarized by
default), so chrome and terminal stay visually distinct.

## Platform support

**Linux, macOS and the BSDs work.** Windows does not, yet — see below.

| Platform | Status |
| --- | --- |
| Linux / X11 / Wayland | ✅ tested |
| macOS | ✅ tested (macOS 14, Intel); app built by `packaging/macos/build-app.sh` |
| FreeBSD et al. | ✅ expected |
| Windows | ❌ no pty backend |

### Why not Windows

Both QMLTermWidget and its upstream [lxqt/qtermwidget](https://github.com/lxqt/qtermwidget)
are **POSIX-pty only**. Their terminal session is built on a vendored KDE KPty,
which calls `openpty()`, `posix_openpt()` and `termios` directly. There is no
ConPTY or winpty code path in either project, so the emulator cannot attach to
a Windows pseudo-console.

Supporting Windows means supplying a different session backend behind the same
QML surface: a ConPTY-backed session object exposing the `QMLTermSession` API
(`shellProgram`, `initialWorkingDirectory`, `startShellProgram()`,
`sendText()`, the `finished`/`titleChanged` signals, and `history`/`currentDir`).
`TerminalPane.qml` is the only file that would need to change. That is real
work, and it is not implemented here.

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

## Licence

GPL-2.0-or-later, to match QMLTermWidget (which is GPL-2.0-or-later, inherited
from QTermWidget).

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
