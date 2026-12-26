# Status

Updated December 25, 2026. Everything here was driven by script, muted, on test
machines whose Direct3D is WARP, Microsoft's software renderer. Every image is a
frame `gpu3d` drew, never a screen read. Nobody has played it by hand yet, and no
level has been won, by script or otherwise.

## In game

![Region 1, level 1, twice](img/game.png)

- The three opening films, in color and at their pace, and skipping them.
- Every menu: one player, the password's six barrels, the ten save slots, the
  multiplayer lobby, all the options pages, *Jump Overboard?*, the pause menu.
- Region 1, level 1: sailing, turning, running aground, firing to both sides (the
  counter goes from 200 to 193), the pause menu.
- Saving to a slot, quitting, and loading it in a new process, into the level.
- Quitting from the main menu: `ExitProcess(0)`.
- The other regions, for half a minute each: a saved game whose level number was
  changed opened regions 2 to 7, each with its own sea and its own music track,
  sailing and firing.

![Regions 2, 3, 4, 5, 6 and 7](img/regions.png)

- The first level's first half, sailed by the script's autopilot (`sail`, `fight`):
  four gates opened, a buoy shot from red to green, two forts burnt down, a chest
  taken, a ship lost and the next one put to sea. It did not get past the narrows
  after the fourth gate.
- *Level Complete* and the level after it, but not earned: the script set the flag
  the game sets at a level's exit, and the next level loaded and was played.
- A password typed by keys on its screen: "Starting Region 2, Level 2".
- Two players on one PC: both joined from the keyboard, and the arena ran with its
  clock, two ships and two panels. Player 2 was not steered.

## Speed

`--profile`, on a test machine without a graphics card (WARP):

| | Pictures a second | Of each picture, Direct3D | The game and the host |
|---|---|---|---|
| Main menu, before | 20 | 45 ms | 5 ms |
| Main menu, now | 39 to 42 | 19 to 21 ms | 5 ms |
| Region 1, level 1 | 33 to 37 | 24 to 26 ms | 3.5 ms |

What was ours was the cost of a Direct3D 11 draw for each of the menu's 1,630
tiles; pcrecomp's `gpu3d` now sends draws of one state together. What is left in the
level is the software renderer filling pixels. The game's own code, lifted, takes
3 to 5 ms: a real graphics card was not tried.

## The wider view and smooth motion

![The same moment, as made and with the wider view](img/wide.png)

Both are off until chosen in F10, and `--classic` has neither. On a test
machine's desktop they were turned on and off in a level, the window pulled to
2.3:1, 16:9 and 9:8, and to fullscreen and back: the picture followed within half a
second, and `overboard.ini` kept both. The pause menu, back to the main menu
(4:3 again) and a new game were looked at too, and the five demos below.

At the edge of a level the wider view can show where the land ends and the sea
goes on: the levels were drawn for 4:3.

The simulation is the same. The five demos the game records its players with were
played with the settings off and with both on, and one of them with each alone and
with `--classic` too, `state` printing the game's random numbers, every live object
and the player's ship 800 times in each run. Every line at a common time was equal.
([testing.md](testing.md) has the commands. The wider view asks for its mode after
the level begins, which takes a picture, so 2% of the times have no partner.)

## Sound

`--wav` keeps what DirectSound plays. Eight half-second windows of effects were
compared with the samples in the player's `RES.RDT`: five match at 0.77 to 0.91,
where the same windows played backwards reach 0.68 at most. The other three have
several effects at once, or none long enough to tell.

The music is the CD's: track 2 in the menus, track 6 in the first level. The
game turns it to 0 before it changes tracks. Track 2's loudest sample is
18,741; at the 86% the game asks for that is 16,117, and 16,126 was measured.

## Setup

`Setup.cmd` from a fresh clone on a test machine, with a folder holding the player's
own zip, and pcrecomp fetched from GitHub (`1ed45b6`): 164 seconds, on a machine that
had Python and the Build Tools. The program it built played one of the recorded demos
with both settings off and on: the same states. From the `.cue` and `.bin` the same files come out.

## The window and the controller

On a test machine's desktop, worked by scripted keys: F11 to fullscreen and back
to the same window, F10's menu, Alt+F4 (`ExitProcess(0)`).

The controller, through a virtual one (`tools/testpad.c`): Start opens and chooses in the
menus and pauses the game, the d-pad and the stick move there; in the level the
stick and A sail and turn, LT and RT fire (200 to 198), Y changes the view and a
press of the right stick opens the map. Back goes back in a menu; B, X, LB and RB
reach the game's keys for boost and weapons, and LB and RB turn the dial.

`--classic` is a 640x480 window with a place of its own in `overboard.ini`, no
controller, and the menus as they were.

## Repeats

The same short script (skip the films, move in the menu), 32 times in a row, half
of them `--classic`: the menu moved every time. Before the last toolkit fix two
runs in sixteen heard no key: pcrecomp took the game's keyboard for its mouse.
That was in scripted runs only; a real keyboard does not pass through that code.

## Not tried

Playing by hand; a real graphics card; a real controller; winning a level, a
region or the game, so the films after them; steering player 2; the game's own
resolution, sky and filter settings beyond a look at their page; a real CD in a
drive.
