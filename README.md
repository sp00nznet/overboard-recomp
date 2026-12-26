# Overboard! — Static Recompilation

Static recompilation of Psygnosis's **Overboard!** for Windows (1997; the
pirate-ship game sold as *Shipwreckers!* in North America) from its shipping
`OB.EXE` to C, linked into one 32-bit host on
[pcrecomp](https://github.com/sp00nznet/pcrecomp)'s `native32` runtime. Its
Direct3D is drawn by pcrecomp's `gpu3d` on Direct3D 11. No emulator, and the
binary is not patched.

![Region 1, level 1, in a 1024x576 window](docs/img/level.png)

## What the recomp adds

- **It runs without a 1997 graphics card.** The game has no software renderer:
  it needs a DirectX 3 accelerator, and draws with execute buffers Windows no
  longer has a driver for. Here they are drawn on Direct3D 11.
- **Every pixel of the window**: the sea, the ships and the town are real 3D,
  drawn at the window's own size with 4x multisampling.
- **A wider view** (F10, *Wider view*; off at first): in the levels the picture
  fills a wide window, up to 21:9. The game draws the sea at the sides itself;
  nothing is stretched and nothing is cut off. Films and menus stay 4:3.

  ![The same moment of the game's own demo, as made and with the wider view](docs/img/wide.png)
- **Smooth motion** (F10, *Smooth motion*; off at first): the 1997 game puts every
  corner on a whole pixel of 640x480, so in a big window ships and shores step.
  With this they are placed on quarters of one. The game's own rules run the same.
- **Its own window**: F11 or Alt+Enter gives borderless fullscreen, F10 a
  settings menu; kept in `overboard.ini`. The picture is 4:3, as made, unless you widen it.
- **The CD's music from your image**, with the game's own volume slider and
  fades, which Windows has not answered since Vista.
- **An Xbox controller** for player 1; `controller.ini` (F10, *Edit
  controller.ini*) changes it.
- **Nothing to install**: no registry keys (a private `overboard.reg` beside the
  program holds what the installer wrote). Saves and settings are in `saves\`
  beside the program.
- For harnesses: `--headless`, `--watchdog S`, `--wav FILE`, `--size WxH`,
  `--step MS` (a clock of its own), `--profile` and `--script FILE`, a player made
  of text: keys, waits, sailing, screenshots, the game's state.

`--classic` is the look of 1997: a 640x480 window, the game's own filter, no
smoothing, no wider view, no controller, and your settings left alone.

**It was tested by script, not played by hand**, and only with Microsoft's
software renderer. No level has been won yet: the script gets about halfway
through the first one. [docs/STATUS.md](docs/STATUS.md) says what was run.

## Getting started

You need **your own Overboard! CD** for Windows, as an image that has its
music: the `.cue` and `.bin`, or a `.zip` of them. This repository contains no
game files and no generated source.

1. Download this repository and unzip it somewhere with 3 GB free.
2. Double-click **`Setup.cmd`**. It checks the tools (Python, Visual Studio
   2022 C++) and asks before it installs any, asks for your image, copies the
   game to `game\`, lifts, builds, and makes a shortcut.
3. Double-click `Overboard!` in that folder.

By hand:

```
py -3 tools\gamefiles.py "E:\images\overboard.zip"   (or a .cue, or a drive)
py -3 tools\catalog.py       # work\overboard.functions.json
py -3 run_lift.py            # src\recomp\gen\, 0 errors expected
build.cmd                    # build\overboard.exe
build\overboard.exe --run
```

This needs a pcrecomp with `d3d6`'s DirectX 3 devices (25 December 2026); Setup
checks, and says so if yours is older.

**The CD check is still there.** The game counts the audio tracks and compares
the lengths of 19 of them at every start. Your image answers it, so no disc has
to be in the drive; nothing was removed. From a CD in the drive, or a copy with
no audio, only the program and its data are copied, and the game will ask for
its CD unless the disc stays in.

## Playing

The game's own defaults, all changeable in its Options (the ship's wheel).

| Key | |
|---|---|
| Up, Down | sail, slow down |
| Left, Right | turn |
| Right Ctrl | boost |
| , and . | fire to the left, to the right |
| J, K, L | choose a weapon; the next, the one before |
| Space | map |
| Tab | change the view |
| Enter | pause; choose in a menu |
| Backspace, Esc | back; quit |
| F10 | the window's settings |
| F11, Alt+Enter | fullscreen |

| Controller | |
|---|---|
| Left stick, d-pad | sail and turn |
| A, B | sail, boost |
| LT, RT | fire to the left, to the right |
| X, LB, RB | choose a weapon |
| Y, right stick pressed | the view, the map |
| Start, Back | pause or choose; back |

If you change player 1's keys in the game, change `controller.ini` with them:
the controller presses these keys.

Films are skipped with Esc or Enter. The game draws at the window's own size,
so there are no scaling modes to pick, and it has no use for a mouse.

The first weapon is the cannon in the bow: both fire keys shoot it ahead.
Broadsides and the rest are picked up on the way.

## Status

**In game; no level won yet.** See **[docs/STATUS.md](docs/STATUS.md)** for what was measured and
what was not tried.

| Module | Base | Entries | What it is |
|---|---|---|---|
| `OB.EXE` | `0x00400000` | 6,318 | the whole game (Watcom C, static runtime) |

0 lift errors, 0 unresolved imports.

![The main menu, single player, a saved game, the options](docs/img/menus.png)

## Documentation

- [docs/STATUS.md](docs/STATUS.md): what runs, with evidence.
- [docs/bringup.md](docs/bringup.md): how the game is built, the walls met.
- [docs/testing.md](docs/testing.md): scripted runs and the checks.
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md),
  [CONTRIBUTING.md](CONTRIBUTING.md), [NOTICE.md](NOTICE.md).

## Contributors

See [CONTRIBUTORS.md](CONTRIBUTORS.md) for who did what, and
[CONTRIBUTING.md](CONTRIBUTING.md) before a pull request.

## License

MIT for this repository's own code ([LICENSE](LICENSE)). The game is © 1997
Psygnosis Ltd.; none of its files, and nothing generated from them, is in this
repository ([NOTICE.md](NOTICE.md)).
