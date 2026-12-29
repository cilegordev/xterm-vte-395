# xterm-vte

A terminal emulator for X with the classic **xterm command line**, built on
**GTK 3** and the **VTE** widget, with a **Meson** build system.

The window looks and behaves like the VTE demo terminal (`vte-2.91`). The command line options, X resources, `resize`, `uxterm` and `koi8rxterm` of xterm are kept, so existing launchers and scripts keep working.

## Features

- Terminal emulation, Unicode, true colour, hyperlinks and input handling from VTE
- Tabs as in xfce4-terminal. A new tab starts the shell in the directory of
  the current tab, and the tab bar is shown with two or more tabs
- Header bar with copy, paste, find and new tab buttons and a gear menu
  (new tab, close tab, new terminal, copy as HTML, find, reset, input enabled, full screen, about)
- Search popover with match case, whole word, regular expression and wrap around
- Ctrl+click opens URLs and OSC 8 hyperlinks
- The window opens with 80x24 cells at its natural size and is mapped once,
  so there is no resize or flicker at start
- Placement is left to the window manager, which means settings such as
  "center new windows" of Xfce just work
- No right click menu, as in classic xterm
- Configuration from INI files, X resources and the command line
- Small `resize` tool and the `uxterm` and `koi8rxterm` wrappers
- Man pages and a desktop entry

## Requirements

* C, Ninja, pkg-config and glib-compile-resources
* Meson 1.0 or newer
* GTK 3.24 or newer
* VTE (vte-2.91) 0.74 or newer
* GLib 2.66 or newer
* Optional: libX11 headers, for X resources and WINDOWID

## Install dependencies

Debian base:

```bash
sudo apt install gcc meson ninja-build pkg-config libglib2.0-dev-bin libgtk-3-dev libvte-2.91-dev libx11-dev desktop-file-utils
```

Fedora base:

```bash
sudo dnf install gcc meson ninja-build pkgconf-pkg-config glib2-devel gtk3-devel vte291-devel libX11-devel desktop-file-utils
```

Arch base:

```bash
sudo pacman -S gcc meson ninja pkgconf glib2-devel gtk3 vte3 libx11 desktop-file-utils
```

## Build and install

Run these in the source directory.

```bash
meson setup build --prefix=/usr --sysconfdir=/etc
meson compile -C build
sudo meson install -C build
```

| Option | Effect |
| --- | --- |
| `-Dx11=disabled` | Builds without Xlib. X resources are not read and `WINDOWID` is not exported |

Start the terminal with `xterm`.

## Test

After compiling:

```bash
meson test -C build
```

## Uninstall

```bash
sudo ninja -C build uninstall
```

Your settings in `~/.config/xterm/` stay on disk.

## Configuration

Sources are read in this order and later ones win:

1. `/etc/xdg/xterm/xterm.conf`
2. `~/.config/xterm/xterm.conf`
3. X resources from `xrdb`, for lines that start with `XTerm`, the instance name or `*`
4. Command line options and `-xrm`

Set `XTERM_CONFIG` to read a single file instead of the first two.

The files use INI syntax. Key names ignore case, `-` and `_`, so `saveLines`,
`save-lines` and `scrollback` are the same key. The default file is
[`data/xterm.conf`](data/xterm.conf).

| Key | Default |
| --- | --- |
| `face-name`, `face-size`, `font` | DejaVu Sans Mono, 12 |
| `foreground`, `background`, `cursor-color` | white, black, theme |
| `color0` to `color15` | VTE built-in palette |
| `scrollback` | 10000 |
| `scrollbar`, `scrollbar-left` | true, false |
| `login-shell`, `hold`, `reverse-video` | false |
| `cursor-blink`, `cursor-shape` | system, block |
| `audible-bell`, `bold-colors` | false |
| `mouse-autohide` | true |
| `scroll-on-output`, `scroll-on-keystroke` | false, true |
| `url-matching` | true |
| `word-chars` | `-./?%&#:_=+@~` |
| `term-name` | `xterm-256color` |
| `encoding`, `utf8`, `cjk-width` | locale, default, 1 |
| `sixel-graphics` | false, needs a VTE built with sixel |
| `maximized`, `fullscreen` | false |

### Environment

The child process gets `TERM`, `COLORTERM=truecolor`, `XTERM_VERSION`,
`XTERM_SHELL`, `XTERM_LOCALE` and, on X11, `WINDOWID`. `SHELL` selects the
shell. `XTERM_PROGRAM` selects the binary used by `uxterm` and `koi8rxterm`.

## Usage

```sh
xterm
xterm -T "My title" -e htop
xterm -fa "DejaVu Sans Mono" -fs 14 -fg white -bg black
xterm -xrm 'XTerm*scrollBar: false'
xterm -hold -e ls
```

### Options

A `+` in front of a boolean option turns it off.

| Option | Meaning |
| --- | --- |
| `-e command args` | Run a command instead of the shell. Must be the last option |
| `-T title`, `-title title` | Window title |
| `-fa face`, `-fs size` | Font face and size |
| `-fn font` | Pango description or XLFD name |
| `-fg`, `-bg`, `-cr` | Foreground, background and cursor colour |
| `-rv` | Reverse video |
| `-sb`, `-leftbar`, `-rightbar` | Scroll bar and its side |
| `-sl lines` | Lines of scrollback |
| `-ls` | Login shell |
| `-hold` | Keep the window after the command exits |
| `-bc` | Blinking cursor |
| `-vb` | No audible bell |
| `-sk`, `-si` | Scroll on key press, scroll on output |
| `-u8`, `-k8` | UTF-8 or KOI8-R |
| `-maximized`, `-fullscreen` | Start maximised or full screen |
| `-class name`, `-name name` | `WM_CLASS` class and instance |
| `-tn name` | Value of `TERM` (default `xterm-256color`) |
| `-xrm resource` | Set an X resource |
| `-display display` | X display to use |
| `-version`, `-help` | Print and exit without opening a window |

`-geometry` is accepted and ignored. Legacy options such as `-ah`, `-aw`,
`-cm`, `-mb`, `-t`, `-ms`, `-b` and `-bw` are accepted and have no effect.
`-into` and `-S` are not supported.

### Keys and mouse

| Input | Action |
| --- | --- |
| Shift+Ctrl+C or Ctrl+Insert | Copy |
| Shift+Ctrl+V | Paste |
| Shift+Insert | Paste the primary selection |
| Shift+Ctrl+A | Select all |
| Shift+Ctrl+F | Open the search popover |
| Shift+Ctrl+T, Shift+Ctrl+W | New tab, close tab |
| Ctrl+PageUp, Ctrl+PageDown | Previous and next tab, with two or more tabs |
| Shift+Ctrl+PageUp, Shift+Ctrl+PageDown | Move the tab, with two or more tabs |
| Alt+1 to Alt+9 | Go to a tab, when that tab exists and there are two or more |
| Middle click on a tab | Close the tab |
| Shift+Ctrl+Plus, Shift+Ctrl+Minus | Larger and smaller font |
| Shift or Ctrl with keypad Plus or Minus | Larger and smaller font (handled by VTE) |
| Shift+Ctrl+0 | Normal font size |
| F11 | Enter or leave full screen |
| Ctrl+click | Open the URL under the pointer |
| Middle click | Paste the primary selection |

<details>
<summary><b>How the window size is chosen</b></summary>

The terminal is asked for 80x24 cells and the window is shown with the natural
size that results. GTK adds the header bar and the shadow of the client side
decoration by itself. Size hints are set only after the first map, because
hints that are set earlier lack the decoration sizes and make GTK round the
height down and lose a row. Zooming the font resizes the window so that the
grid stays the same.

</details>

<details>
<summary><b>Project layout</b></summary>

```text
src/        C sources: main.c, config.c, config.h, resize.c
data/       default config, desktop entries, appdata, icons, UI files
data/ui/    header bar and search popover in GtkBuilder format
man/        manual pages
scripts/    uxterm and koi8rxterm wrappers
tests/      tests run by meson test, including the comment style check
docs/       upstream documents kept for reference
```

</details>

<details>
<summary><b>Contributing</b></summary>

Comments and documentation in this project do not use the semicolon
character. `meson test` checks this rule for C comments and for all text,
build, script and man page files. License texts, upstream documents and
desktop entries are exempt.

</details>

## Limitations

- The terminal engine is VTE, so only the escape sequences that VTE supports are available.
- Tektronix 4014 and ReGIS are not available.
- The Xt menus and `XTerm.ad` are replaced by the GTK menu and `xterm.conf`.
- `-geometry` and the window position are ignored because the window manager decides.
- `-into` and `-S` are not supported.
- utmp logging is not done.
- Right click does not open a menu.

## Credits

- The UI definitions and the window logic are derived from the VTE demo terminal (`src/app` of vte 0.74, Christian Persch).
- Icons, desktop entry, appdata and the documents in `docs/upstream` come from xterm by Thomas E. Dickey.

xterm-vte is not affiliated with the xterm or VTE projects.

## License

The program is licensed under **GPL-3.0-or-later**, see [`LICENSE`](LICENSE). The material from xterm listed in Credits keeps the X11 license, see [`LICENSE.X11`](LICENSE.X11). The text of the GPL and the upstream documents are kept verbatim.
