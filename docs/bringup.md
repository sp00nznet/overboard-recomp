# Bring-up

What stood between `OB.EXE` and the game, and how each was settled.

## The program

Watcom C, October 24, 1997, 1,125,376 bytes, base `0x00400000`, entry
`0x00474D4E`, not packed. Watcom hides functions from a plain walk, so
`tools/catalog.py` seeds the runtime's init records and the code pointers in the
data. 6,318 functions, 0 lift errors, 2 instructions with no lift (`aas`, in
bytes that are most likely data).

The disc holds the game loose: `OB.EXE`, `RES.RDT` (its resources, 115 MB) with
two indexes, and five films (`.MPX`). The InstallShield cabinet, `DATA1.CAB`,
lists those same files and holds nothing else of the game's; `_SYS1.CAB` and
`_USER1.CAB` are the installer's own parts. What the installer adds is seven values under
`HKLM\SOFTWARE\Psygnosis\Studios\Overboard!`, which the host writes to its
private `overboard.reg`. `Path` is where the game keeps `ob.cfg` and
`SaveGame.000` to `.009`, and nothing else, so it points at `saves\`.

## One renderer

There is no software renderer: the disc's readme asks for "some form of 3D
acceleration hardware", and the game stops with a message box without one.
`S3DETDLL.DLL` only tells the game whether the card is an S3 ViRGE, for that
card's workarounds; the host answers "no S3" and never loads it.

It is a DirectX 3 game: `IDirect3D`, a device asked of the back buffer, execute
buffers of already transformed vertices. pcrecomp's `d3d6` answered DirectX 5 and
6; it answers this now, and `gpu3d` draws it on Direct3D 11.

## Walls

- **"Overboard! has not been installed properly".** The game lists its registry
  values (`RegEnumValueA`); the private registry had no such call. Added.
- **A crash on the way out of a failed start.** No 640x480 in 16 bits was
  listed: the game asks `IDirectDraw2`, and the 16-bit modes were only added to
  `IDirectDraw`'s list. Added there too.
- **Few textures.** `GetAvailableVidMem` answers 0 with no display driver of the
  old kind. It answers 64 MB now.
- **Black films.** The film player opens a DirectDraw of its own, sets 640x480 in
  32 bits, makes a primary with no back buffer and writes into it. `d3d6` now
  gives it a surface in that mode and shows it at every unlock.
- **A crash at the menu.** Its pictures are surfaces with a format of their own
  and only `SYSTEMMEMORY` in their caps; on a 32-bit desktop DirectDraw makes one
  only when it is also called an offscreen one.
- **Lines across the sea.** At its first screen the game draws two squares and
  reads the pixel at (50, 100) back (`0x0046B664`), to learn whether the card fills
  a polygon's bottom edge too; if it does, every tile's bottom moves up one line
  (`0x0042E042`). We draw at the window's size, where that edge covers part of
  the pixel, so the game corrected a fault that was not there and left a gap
  between the rows of tiles. The host keeps the flag (`0x004B84D4`) at 0, the
  answer of a card that follows the rule.
- **The music slider did nothing.** It sets the volume of the CD's auxiliary
  device, which Windows has not listed since Vista. `native32_cdaudio` answers
  one now, and scales the music by it.
- **No keyboard at all, when another window was in front at start.** The game
  acquires its DirectInput keyboard once, at start, and drops it when that fails
  (`0x0044FF1C`). The host turns on `native32_input_reacquire`: the first call answers
  yes, and each read of a keyboard that is not acquired tries again.

## The CD check

At every start the game opens `cdaudio`, wants 31 tracks and compares the lengths
of tracks 2 to 20 with a table (`0x004B6454`): "Overboard! requires the original
CD to run." It is lifted as it is. `game\music.cue`, made from the player's own
image, has those tracks, so it passes; with any other disc it does not.

## For a wider and sharper picture

- Vertices reach Direct3D as whole 16-bit screen coordinates
  (`0x0046B4D4` projects, `0x0042DC14` clips and draws the sea), so at a larger
  window the 3D is smooth at its edges but moves in steps of a 640x480 pixel. A
  sharper motion needs the fraction the projection throws away.
- The game itself takes any listed 16-bit mode (16 at most) from its pause menu;
  its projection scales with the mode's size (`0x004CA53C`). Listing the window's
  own size there is the shortest way to a sharper and a wider picture both.
- The screen's edges are at `0x004E255C` and `0x004E2560` (width, height), and the
  clip rectangle at `0x004E21D0` to `0x004E21DC`.
- Textures are 16-bit, up to 256x256, four sea tiles to a page.
- The line across the weapon dial: its halves meet exactly, at y = 102, but the
  game adds a tenth of a texel to its texture coordinates (`0x00455BF6`,
  `0x00461529`, `0x00464B9A`), enough to pick the right texel at 640x480. In a
  larger window the last row falls past the picture, on a hole of the texture page.
- In the levels the game draws 260 to 590 batches and 500 to 1,050 triangles a
  picture; the menu, whose pictures are cut into tiles, 1,640 and 2,580.
