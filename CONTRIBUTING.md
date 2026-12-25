# Contributing

- Never commit game files: nothing from `game\` or `work\`, and no lifted C
  (`src/recomp/gen/`). `.gitignore` covers them; check `git status` anyway.
- No code from other projects about this game unless its license is
  compatible with MIT and it is credited.
- No IDA or other commercial tools; pcrecomp's own pipeline only.
- Fixes that help other recomps go to pcrecomp, not here.
- Screenshots come from `--script`'s `shot`, never from the screen.

Before a pull request:

1. `py -3 run_lift.py` reports 0 lift errors.
2. `build\overboard.exe` (dry run) prints 0 unresolved.
3. The scripts in [docs/scripts](docs/scripts) still reach the game.
