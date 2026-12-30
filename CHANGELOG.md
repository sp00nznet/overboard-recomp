# Changelog

## [0.1.0] - 2026-12-30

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
- *Wider view* (F10, off at first): the levels fill a wide window, up to 21:9, by
  the game's own drawing; films, menus and the lens stay as they were.
- *Smooth motion* (F10, off at first): the scene's corners on quarters of a
  640x480 pixel, not on whole ones.
- The line across the weapon dial in larger windows is gone, and the specks beside
  its digits: the filter mixed in the holes around the pictures.
- The main menu draws twice as fast without a graphics card: pcrecomp's `gpu3d`
  sends draws of one state together.
- `--step`, `state`, `sail` and `fight` in scripts, `--profile`, and
  `tools/compare_states.py`: the same script gives the same game state with every
  setting on and off, over the game's own five recorded demos.
