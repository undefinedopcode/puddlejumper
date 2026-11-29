# PuddleJumper

A terminal for Linux, macOS and Windows that keeps all your sessions in one
window:
local shells, tmux sessions, [Rex](https://superlogical.com) and
[atlantis](https://github.com/undefinedopcode/atlantis) sessions on other
machines, and VNC, RDP and web tabs beside them.

![PuddleJumper: a sidebar of tabs with live previews, local and Rex sessions, and a window split into three panes running zsh, micro and vim](docs/screenshot.png)

## Features

- **Tabs and split panes**, with a sidebar of live previews grouped by host
  or session, or a classic tab strip.
- **Workspaces**: sets of tabs you switch between, saved and restored, with
  project files (smug-style YAML) that open a folder's tabs and commands.
- **tmux, natively.** A tmux session's windows are tabs and its panes are
  panes, drawn by PuddleJumper, so scrollback, search and copy work as in any
  other tab.
- **Rex and atlantis sessions**: sessions on a server that outlive the
  window. Close PuddleJumper, or lose the connection, and they're attached
  again next time, from here or any other Rex client.
- **Remote desktops and the web** in tabs: VNC, RDP and web pages.
- **On Windows**, shells run in a pseudoconsole, and WSL distributions are
  new-tab entries (tmux works through WSL too).
- **Colour schemes** that follow your desktop's light and dark mode, a
  scheme editor, imports from Ghostty and Konsole themes, and minimum
  contrast.
- **Programs that come back.** Claude Code, Codex and OpenCode are started
  again where they were when a tab is restored, by rules you choose.
- **Inline images** (the kitty graphics protocol), activity and silence
  alerts, screenshots of a region or the whole terminal, and profiles.

The [user guide](docs/user-guide.md) describes all of it.

## Install

### Arch Linux

```ini
# /etc/pacman.conf
[puddlejumper]
Server = https://github.com/undefinedopcode/puddlejumper/releases/download/arch-$arch
```

```sh
curl -fsSL https://github.com/undefinedopcode/puddlejumper/releases/download/arch-x86_64/puddlejumper.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key 5C92C7FD64DAB8EFD20667A0F456F750ECB36FB4
sudo pacman -Sy puddlejumper
```

### Ubuntu 26.04

```sh
sudo curl -fsSLo /etc/apt/keyrings/undefinedopcode.asc \
  https://github.com/undefinedopcode/puddlejumper/releases/download/deb-ubuntu-26.04/puddlejumper.asc
echo 'deb [signed-by=/etc/apt/keyrings/undefinedopcode.asc] https://github.com/undefinedopcode/puddlejumper/releases/download/deb-ubuntu-26.04 ./' \
  | sudo tee /etc/apt/sources.list.d/puddlejumper.list
sudo apt update && sudo apt install puddlejumper
```

### Fedora

```sh
sudo dnf config-manager addrepo \
  --from-repofile=https://github.com/undefinedopcode/puddlejumper/releases/download/repodata/puddlejumper.repo
sudo dnf install puddlejumper
```

These repositories are rebuilt from `main` on every push, so updates arrive
with your system's. They're signed with the key `undefinedopcode packages`,
fingerprint `5C92C7FD64DAB8EFD20667A0F456F750ECB36FB4`; check that it's the
one shown before you trust it. [packaging/README.md](packaging/README.md)
has the details.

### macOS

There's no download yet. Build the app with
`packaging/macos/build-app.sh`, which needs only Apple's command line tools,
or take one from a run of the macOS workflow (Actions → the run →
Artifacts). The app is signed ad hoc, not notarised: the first time,
Control-click it and choose Open.

### Windows

There's no download yet. In an [MSYS2](https://www.msys2.org) UCRT64 shell,
`packaging/windows/build-app.sh` installs what it needs and builds a
self-contained folder and a zip of it. It needs Windows 10 1809 or later.
The Windows build has no web tabs (Qt WebEngine isn't built for MinGW).

### From source

Qt 6.5 or later (with Qt SVG; Qt WebEngine for web tabs), CMake 3.21,
a C++17 compiler and yaml-cpp; QtKeychain (Qt 6), if found, keeps sign-ins
in the system keychain:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix ~/.local
```

[docs/development.md](docs/development.md) has the details, and building on
macOS and Windows.

## Getting started

- **New tab**: `Ctrl+Shift+T`; **split** right or down: `Ctrl+Shift+E` /
  `Ctrl+Shift+O`. The arrow beside the toolbar's **+** opens a tab with
  another profile.
- **tmux**: the **tmux** menu lists the sessions running on this machine;
  pick one to open it, or start a new one.
- **Rex or atlantis**: **Servers → Connect to Rex Server…**, give its
  address (`http://host:51433`, or `unix:` for this computer's) and pick a
  session or start a new one. To use a particular account on a server that
  serves several (Rex's login server), put it before the host:
  `https://root@build.example.ts.net`. An `https://` server with a
  certificate this computer doesn't trust (a self-signed one) shows its
  SHA-256 and offers to trust it for that host and port, as ssh does a host
  key; compare it with what `atlantis server status` prints. An atlantis
  server that asks for an SSH key is signed in to with ssh-agent's keys,
  each in turn (atlantis `docs/identity.md`, SSH keys). A server behind an
  identity-aware proxy (Cloudflare Access, Pomerium, oauth2-proxy) needs a
  sign-in command, set on its page under **Settings → Servers**: it prints
  the headers that get past the proxy, such as
  `echo "cf-access-token: $(cloudflared access token -app=$ATLANTIS_SERVER)"`
  (atlantis `docs/identity.md`, Auth proxy). With short-lived SSH
  certificates, a server's **Certificate login** command (`step ssh login`,
  `tsh login`) gets a new one when the last has expired; without it, the
  refusal says which certificate expired. One that signs in with an
  identity provider (Google, Entra ID, Okta) opens it in the browser, and
  renews the sign-in by itself (atlantis `docs/identity.md`, OIDC); built
  with QtKeychain, the sign-in is kept in the system keychain (Secret
  Service or KWallet, macOS Keychain, Windows Credential Manager) and
  survives a restart, otherwise it lasts while PuddleJumper runs. The
  **Servers** menu shows who the current Rex session is signed
  in as, how, and until when; **Sign Out** forgets the sign-in (the
  keychain's too) and disconnects, until **Sign In** on the tab signs in
  afresh (another key, or another account). Saved servers stay in the **Servers** menu,
  and once one is connected, right-clicking a tab offers a new session on it.
- **VNC, RDP, web**: **File → New VNC Tab…**, **New RDP Tab…**,
  **New Web Tab…**.
- **Workspaces**: the switcher at the far left of the toolbar.
  `Ctrl+Shift+PgDown` and `PgUp` move between them.
- **Settings**: `Ctrl+,`, or the gear at the far right.

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+T` / `Ctrl+Shift+W` | New / close tab |
| `Ctrl+Shift+E` / `Ctrl+Shift+O` | Split right / down |
| `Ctrl+Shift+X` | Close pane |
| `Ctrl+Shift+N` / `Ctrl+Shift+M` | Next / previous pane |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next / previous tab |
| `Ctrl+Shift+PgDown` / `Ctrl+Shift+PgUp` | Next / previous workspace |
| `Ctrl+Shift+F` | Find in terminal |
| `Ctrl+Shift+S` / `Ctrl+Shift+P` | Screenshot a region / the whole terminal |
| `Ctrl+Shift+C` / `Ctrl+Shift+V` | Copy / paste |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom in / out / reset |
| `Ctrl+Shift+B` | Toggle the sidebar |
| `Ctrl+,` | Settings |
| `Ctrl+Shift+Q` | Quit |

Plain `Ctrl`+letter keys are left to the program in the terminal: `Ctrl+Q`
quits micro, not PuddleJumper.

## Platforms

| Platform | Status |
| --- | --- |
| Linux (X11 and Wayland) | tested; packages for Arch, Ubuntu 26.04 and Fedora |
| macOS | tested (macOS 14); built for Apple silicon and Intel |
| FreeBSD and the other BSDs | expected to work |
| Windows 10 1809 and later | works, built with `packaging/windows/build-app.sh`; no web tabs |

## Documentation

- [User guide](docs/user-guide.md): settings, tab layouts, colour schemes,
  profiles, workspaces, tmux, program status and resume, images, web tabs,
  screenshots, desktop integration.
- [Developing](docs/development.md): building, the project's layout,
  implementation notes.
- [Packaging](packaging/README.md): the Linux repositories, and building the
  packages.
- [Patches to QTermWidget](third_party/qtermwidget/PUDDLEJUMPER.md).

## Licence

GPL-2.0-or-later, to match QTermWidget, whose terminal engine it uses.
