# penumbra

*a personal fork of [lilith](https://github.com/ohto121/lilith) by ohto121, renamed.*

a wlroots-based wayland compositor. you get an endless canvas and windows float
on top of it wherever you drop them (or tile them per tag when you want). the
canvas can be panned and zoomed, so you can spread stuff out across a huge
desktop and zoom out to look at it all, like a whiteboard. it renders through
[scenefx](https://github.com/wlrfx/scenefx).

this fork adds a live settings app, a pywal-themed bar, orbit and globe
overview modes, several tiling layouts, pen/touch support and a lot of
animation options. everything is optional and changes live.

screenshots of it in daily use are over in the dotfiles of
[ceapeapea](https://github.com/ceapeapea/lilith-dotfiles), who also rices it
and contributes fixes back here.

## what it does

- floating windows on an infinite canvas: drag things wherever, pan the whole
  view with the mouse, throw a window and it keeps sliding for a bit (inertia)
- double borders: every window has a separate inner and outer border, each
  with its own width and color, plus dedicated variants for focused / urgent /
  unfocused — so you can do subtle stacked outlines or just one plain border
- the canvas zooms with the scroll wheel, and all the animations (tag switch,
  window open/close, zoom) follow the current zoom level so nothing looks off
- `zoomfit` (win+z): zooms so every open window fits on the screen at once.
  mostly used right before taking a screenshot
- magnet snapping while dragging — windows stick to each other's edges and to
  the screen edges, with some positioning logic that keeps a dragged window in
  line with its snapped neighbours
- a built-in status bar (tags, clock, volume, brightness, battery, cpu, ram,
  temperature, keyboard layout). it can sit on any screen edge, can be
  transparent or opaque, hides with an animation, and has its own tag
  switching animation. drawn with fcft/pixman, needs no extra daemon
- **spawn region**: drag a rectangle on the empty canvas and the new window
  opens inside it. you can pick how it looks in config — outline, filled, or
  invisible (SPAWNREGION_STYLE in config_appearance.h)
- by default every tag shares one canvas view; flip `TAG_KEEP_VIEW` in
  `config_animation.h` if you'd rather have each tag remember its own spot
- keyboard layouts (us/ru etc.) with a layout indicator in the bar, proper
  graphics tablet support (pen maps to the window under it), and XWayland for
  the occasional non-wayland thing

![tiled windows with thin outlines](docs/tiled.png)
![globe mode, the eye](docs/eye.png)

## added in this fork

- **settings app** (`penumbra-settings`): theme, bar, windows, motion, keys and
  fastfetch tabs. almost every option changes live through
  `~/.config/penumbra/settings`, no rebuild
- **globe mode** (super+g): all windows live inside a small animated eye — the
  focused window is the pupil, the rest circle it in rings; the eye follows the
  pointer and blinks. super+i inspects a window at full size. a big
  "inside a globe" style with a wireframe and vignette is a setting away
- **orbit mode** (super+shift+o): the focused window is the sun, the others
  orbit it; super+shift+s tilts the ring into 3D
- **tiling layouts** per tag (super+t to tile, super+ctrl+t to cycle): dwindle,
  master, centered, columns, grid, monocle
- **focus border** with a thin outline on the other windows, a focus pop, and
  floating windows that slide apart so you can see where one ends
- **animation styles**: window open/close styles, fullscreen grow, urgent
  wiggle, tag-switch styles, a global speed slider, and an idle-redraw guard
  so nothing is drawn when nothing changes
- **parallax**: the wallpaper drifts with panning, zoom and the pointer, plus
  a faint drifting dot layer
- bar extras: distro logo, battery with icon, wifi/bluetooth, sliders
- pen (Wacom) and touch support, on-screen keyboard button, fingerprint
  unlock for the lock screen (`fingerprint/`), a greetd greeter (`greeter/`)
- `eclipse`: a braille terminal screensaver (orrery with eclipses, an eye, a
  globe, a tunnel) in your pywal colors

![eclipse orrery](docs/eclipse-orrery.png)
![eclipse eye](docs/eclipse-eye.png)

## install

you can build it [by hand](#by-hand) or use the optional install script.

### install script (optional, experimental)

> [!WARNING]
> **the install script is experimental.** it installs packages with sudo, builds
> libraries into `~/.local` and can add a login entry. the package step has not
> been tested on real debian, fedora or fresh arch systems yet. look at
> `./install.sh --dry-run` first, keep another desktop or a tty to fall back on,
> and use it at your own risk. if it breaks, please open an issue.

```
git clone https://github.com/PKpro4/penumbra ~/penumbra
cd ~/penumbra
./install.sh
```

or in one line:

```
curl -fsSL https://raw.githubusercontent.com/PKpro4/penumbra/main/install.sh | bash
```

it asks what you want (full, minimal or pick each part), shows the plan, and
then installs the packages, builds wlroots 0.19 and scenefx 0.4 into `~/.local`
if you don't have them, and builds penumbra. run it as your normal user, it
calls sudo when it needs it.

```
./install.sh --full -y                 # everything, no questions
./install.sh --minimal                 # only the compositor
./install.sh --full --no-eclipse       # leave parts out
./install.sh --dry-run                 # only show what it would do
./install.sh --uninstall
```

packages are handled on arch, debian 13+ and fedora (and distros based on
them). anywhere else install the dependencies yourself; the script tells you
what is missing and does the rest. keep the source folder: penumbra runs from it
and rebuilds itself when your wallpaper colors change.

### by hand

no script needed. with wlroots 0.19, scenefx 0.4, libinput, libxkbcommon, libdrm, fcft, pixman,
xcb-util-wm and xwayland installed:

```
make
sudo make install    # binary ends up in /usr/local/bin
penumbra             # from a tty, not from inside another compositor
```

works from a tty; if you use a display manager that reads wayland-sessions it
should be able to start penumbra directly.

## config

everything lives in `config/`. yes, all of it:

- `config_appearance.h` — borders, gaps, wallpaper, the spawn region
- `config_animation.h` — tag switch / open / close / zoom animations, inertia
- `config_bar.h` — the status bar: position, modules, colours, font
- `config_input.h` — keyboard layouts, touchpad, tablet
- `config_keys.h` — commands and all the key/mouse bindings

every single option is commented, and colors are just `0xRRGGBBAA` hex so you
don't need a converter. rebuild after editing (`make`), then restart.

as an example, one wallpaper hack worth knowing: by default the compositor
doesn't draw a wallpaper itself, it leaves it to whatever you run (swaybg or
anything else). set `wallpaper_path` in `config_appearance.h` if you'd rather
have an image that follows the canvas zoom.

### pywal16 palette

The colors in `config_appearance.h` and `config_bar.h` come from a pywal16
palette. a fresh clone starts with a default one; to make your own (the
installer puts the needed pywal template from `templates/` in place):

```
wal -i ~/Downloads/wey.jpg -n      # dark palette -> ~/.cache/wal/penumbra-colors.h
cp ~/.cache/wal/penumbra-colors.h wal_colors.h
make
```

The `wal-penumbra` helper does that, rebuilds, updates `wallpaper_path`, and
recolors GTK, X resources, btop and the rest of the desktop:

```
wal-penumbra ~/Downloads/wey.jpg
```

It generates the dark palette by default. Use `WAL_LIGHT=1 wal-penumbra ...` if
you ever want the light variant instead. Restart penumbra after a palette change to
pick up the new compiled colors.

Start the compositor through `penumbra-session` rather than bare `penumbra`: it
merges the pywal X resources into XWayland, so `st` (and other X11 apps) get the
palette at startup instead of falling back to their compiled colors. Quit any
running session first (`Super+Shift+Q`); the helper refuses to start a nested
compositor.

## some keys (see config_keys.h for the full list)

- win+q terminal, win+c close, win+f fullscreen, win+shift+q quit
- win+r launcher, win+tab center a window and focus it
- win+1..9 tags, win+arrows pan the canvas, win+home reset it
- win+left-drag on a window moves it, win+right-drag resizes it, scroll zooms
- win+w,a,s,d focus by direction, win+shift+arrows pan the canvas
- win+b hides the bar, win+ctrl+b cycles which edge it's on
- win+g globe/eye mode, win+i inspect, win+shift+o orbit, win+shift+s orbit 3D
- win+t tiling on/off, win+ctrl+t next layout, win+ctrl+h / l resize the split
- win+alt+o rotates the screen, win+l locks it

## credits

penumbra is a fork of [lilith](https://github.com/ohto121/lilith) by ohto121,
which is built on top of dwl, sway and wlroots — the LICENSE* files list who did
what in the parts that come from other projects. the infinite-canvas compositor
itself is ohto121's work; the additions listed above are this fork's. the orbit
idea is inspired by [progressive](https://github.com/nszmak35/progressive)
(reimplemented, no code copied). GPLv3, like the upstream.

the rice (pywal colors, session scripts, the bar setup, screenshots) is
maintained by [ceapeapea](https://github.com/ceapeapea), who is also the
first collaborator — go check
[his dotfiles](https://github.com/ceapeapea/lilith-dotfiles) if you want it
preconfigured.
