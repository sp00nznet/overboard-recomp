# Testing

Every run is `overboard.exe --run --headless --script FILE`, muted
(`PCRECOMP_MUTE=1`), on a test machine. The scripts are in [scripts](scripts):

| Script | What it does |
|---|---|
| `boot.txt` | the three films, not skipped |
| `level.txt` | skips the films, starts region 1 level 1, sails, turns, fires, pauses |
| `explore.txt` | every menu |
| `save.txt`, `load.txt` | saves slot 1 as "abs"; a new process loads it into the level |
| `quit.txt` | out of the game from the main menu |
| `region.txt` | loads slot 1, sails and fires: byte `0x21` of `SaveGame.000` is the level, 1 to 27 |

The commands are listed at the top of `src/runtime/script.c`. `shot NAME` keeps
the picture the game presents next, never the screen. `--wav FILE` keeps what
DirectSound played. Each CD track's end logs its loudest sample and its volume.

What to look for: `[exit] ExitProcess(0)` at the end of `quit.txt`; no
`=== fault` in any log; `SaveGame.000 -> ok` in `load.txt`'s.

`tools/testpad.c` is a controller for machines without one.

pcrecomp's own checks for what this game added: `runtime/gpu3d/d3d6_selftest.c`,
`runtime/native32/reg32_selftest.c`, and `mcicd32.c` with `MCICD32_SELFTEST`.
