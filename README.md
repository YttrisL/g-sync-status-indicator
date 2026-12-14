# G-Sync status widget for Windows

A tiny always-on-top overlay that shows, at a glance, whether G-Sync is working **right now**.

The NVIDIA Control Panel tells you that G-Sync is enabled, not whether it is at work at this moment. This widget
does: white on the desktop, green once your game has engaged it. It only reads from the NVIDIA driver and never
changes a G-Sync setting.

![The states, on a dark and a light background](docs/states.png)

| Text | Meaning |
|---|---|
| **G-SYNC OFF** (white) | A monitor is set up for G-Sync, and G-Sync is not at work (normal on the desktop) |
| **G-SYNC ON** (green) | G-Sync is at work, typically because a game is running |
| **G-SYNC N/A** (grey) | No chosen monitor is set up for G-Sync, G-Sync is turned off in the NVIDIA Control Panel, or there is no NVIDIA driver |

## Put it on a second screen

**This widget is meant to sit on another screen than the one you play on.** An always-on-top window over a game can
disturb the very thing it reports: Windows may then have to mix the widget into the game's picture, which can
interfere with G-Sync and cause stutter or flicker. A game in exclusive fullscreen would also simply hide it.

So after the first start, drag it to your second screen and lock it there. It watches the G-Sync monitor from
wherever it is.

## Features

- **Live G-Sync state**, read from the NVIDIA driver each time you switch windows, and every 2 seconds.
- **Read only**: a status light, not a switch. Clicking it changes nothing.
- **Choose your monitors**: every monitor set up for G-Sync by default, or only the ones you tick
  (right-click → *G-Sync monitors*). With several, it shows **G-SYNC ON** as soon as one of them is.
- **Put it anywhere**: drag it anywhere, even over the taskbar, then lock it. It comes back to the same spot
  after a reboot.
- **App exceptions**: list the apps it shouldn't stay on top of. When one of them is in front of the widget, the
  widget steps aside.
- **Your words, your colors**: rename every state and pick its color in a small text file. Changes show up
  instantly. Three text sizes, aligned left, center or right.
- **Blends into your taskbar** (optional): the *Default* theme is bold outlined text, readable over anything.
  The *Windows 10* and *Windows 11* themes use the taskbar clock's own font, size and smoothing, without outline.
- **Featherweight**: one ~220 KB native exe, no runtime to install, no admin rights. It never steals focus and has
  no taskbar button. It doesn't use the network.

## Requirements

- An NVIDIA graphics card with driver 525 or later.
- A G-Sync or G-Sync Compatible monitor plugged into that card, with G-Sync enabled for it in the
  NVIDIA Control Panel (*Display → Set up G-SYNC*).

A monitor listed as *not set up for G-Sync* usually needs one of these: a DisplayPort cable, *Adaptive-Sync / VRR*
switched on in the monitor's own menu, or *Enable settings for the selected display model* ticked in the NVIDIA
Control Panel.

## Install

1. Download this repository (*Code → Download ZIP*) and extract it.
2. Right-click `Install.ps1` → *Run with PowerShell*. It copies the widget to `%APPDATA%\GSyncWidget`, next to its
   settings, sets it to start with Windows and starts it. No admin rights needed.

Rather not install anything? Just run `GSyncWidget.exe` from wherever you like.
To update, simply run the latest `Install.ps1` again: your position, settings and labels are kept.
Don't want it at startup? Untick **Start with Windows** in its right-click menu.

## Use

- **Drag** the text to move it (while *Lock position* is off).
- **Right-click** for the menu: choose the monitors, lock position, theme, text size, text align, edit
  settings, start with Windows, diagnostics, exit.

### When it shows ON

With G-Sync set to *fullscreen mode* only, expect **ON** in fullscreen games and **OFF** otherwise. With
*windowed and fullscreen mode*, a windowed app on the desktop can engage G-Sync too, and the widget then says so.

### Performance

Asking the driver is not free: on the PC it was tried on, one query took about 9 ms on average and 32 ms at worst.
The widget asks on a separate thread, and between two full checks (every 30 seconds) only about the monitors set up
for G-Sync. If you notice hitches in games, raise `Interval` in the settings file.

### Settings file

Labels and settings live in one file, `%APPDATA%\GSyncWidget\settings.ini`: right-click → **Edit settings…**
opens it, and changes apply as soon as you save. Labels are under `[Labels]`, colors under `[Colors]` as
`#RRGGBB`.

| Setting | Meaning |
|---|---|
| `Monitors` | Monitors to watch, separated by `;`. Empty (default) = every monitor set up for G-Sync |
| `Interval` | Seconds between two checks, 1 to 30 (default 2). Switching windows also triggers a check |
| `HideOver` | Programs the widget hides behind when their window covers it (default `vmconnect.exe`) |
| `Theme` | `Default`, `Windows10` or `Windows11` (also in the right-click menu) |
| `Size` | `0` small, `1` medium, `2` large |
| `TextAlign` | Where the text sits in the widget, which is as wide as its longest label: `Left`, `Center` (default) or `Right` (also in the right-click menu) |

Each entry of `Monitors` can be a monitor id (right-click → *Diagnostics* lists them), a hardware id (every monitor
of that model), a monitor name, or the number Windows shows in *Settings → System → Display*.

## Privacy

The widget never connects to the internet: it only asks Windows and the NVIDIA driver about your monitors, and
writes its own settings file. Nothing about you or your PC leaves your computer.

## Compatibility

Windows 11 and Windows 10 (version 1709 or later), NVIDIA only: on other graphics cards it shows **G-SYNC N/A**.

Tried on a real PC with three ASUS VG279QM monitors, one of them set up for G-Sync Compatible. If it shows
something you don't expect, right-click → *Diagnostics* says what the driver reports.

## Build from source

Install Visual Studio 2022 (or Build Tools 2022) with *Desktop development with C++*, then run `build.cmd`.

## License

[MIT](LICENSE)
