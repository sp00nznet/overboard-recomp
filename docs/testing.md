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
| `demo.txt` | one of the game's own five recorded demos, with the game's state every 50 ms |

The commands are listed at the top of `src/runtime/script.c`. `shot NAME` keeps
the picture the game presents next, never the screen. `--wav FILE` keeps what
DirectSound played. Each CD track's end logs its loudest sample and its volume.

## The same game with a setting on and off

`--step 40` gives the game a clock of the script's: 40 ms a picture, however long
the picture took. `state` then prints the simulation in one line: the time, the
level, the game's random numbers, every live object, and the player's place,
course and ship record (but for the voice its sound plays on, which follows the
sound card's time). Two runs of one script
print the same lines, so any line that differs with a setting on is the setting's.

    overboard.exe --run --headless --step 40 --script demo.txt
    overboard.exe --run --headless --step 40 --wide --smooth --size 1280x720 --script demo.txt
    py -3 tools\compare_states.py A.err B.err

`demo.txt` plays one of the five demos Psygnosis recorded: the keys are in the
game, so nothing of ours steers.

`--profile` samples the game's thread every 2 ms; `profile NAME` in a script
writes where the time since the last one went, with `gpu3d`'s share.

What to look for: `[exit] ExitProcess(0)` at the end of `quit.txt`; no
`=== fault` in any log; `SaveGame.000 -> ok` in `load.txt`'s.

`tools/testpad.c` is a controller for machines without one.

pcrecomp's own checks for what this game added: `runtime/gpu3d/d3d6_selftest.c`,
`runtime/native32/reg32_selftest.c`, and `mcicd32.c` with `MCICD32_SELFTEST`.
