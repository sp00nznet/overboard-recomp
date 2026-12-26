# Changelog

## Unreleased

- 2026-12-25: first lift. `OB.EXE` (Windows, October 24, 1997): 6,318 functions,
  0 lift errors, 0 unresolved imports, built at /O1.
- In game through Direct3D: the three opening films, every menu, region 1's first
  level sailed and fired in, a saved game loaded by a new process, a clean quit.
- The CD's music, with the game's volume; its CD check answered by the player's
  own image.
- The sea had gaps between its tiles: the game takes our scaled drawing for a
  graphics card that fills bottom edges, and corrects for it
  ([docs/bringup.md](docs/bringup.md)).
- The keyboard works when another window was in front at start: the game asked for it
  once, and gave up.
- An Xbox controller, as player 1's keys; `controller.ini` changes it.
- `Setup.cmd` takes the `.cue`, or a `.zip` that holds it.
