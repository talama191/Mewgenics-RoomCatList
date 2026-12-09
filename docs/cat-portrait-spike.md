# Cat portrait (2026-12-09)

The cat card draws the game's own cat instead of a schematic one. Nothing from the game is committed: `tools/build_cat_art.py` bakes the art from the user's install into `build/cat_art.bin` (about 12 MB, ignored), the build copies it next to the DLL, and the DLL rasterizes the selected cat on the CPU into a 256 px texture. Without `cat_art.bin`, or when a cat's part records are not recognised, the card keeps the schematic figure.

## What the game ships

| Need | Where | How it works |
|---|---|---|
| Part art | `swfs/catparts.swf` (plain FWS, 6 MB) | `CatBody`, `CatHeadPlacements`, `CatLeg`, `CatTail`, `CatEar`, `CatEye`, `CatEyebrow`, `CatMouth` are sprites. **Frame number = part id.** Mutation ids live in the same frame space as normal parts. |
| Fill and outline | each part frame | A clip mask, a named `tex` sprite (frame = texture id), `scars`, and the black outline on top. |
| Face layout | `CatHeadPlacements` frame = head id | Head art plus anchors `lear rear leye reye mouth` (item anchors are skipped). |
| Body layout | `swfs/familytree.swf`, clip `cat_6`, frame 1 | Seven slots with matrices: `tail leg2 arm2 body leg1 arm1 head`. Arms use `CatLeg`. |
| Colour | `textures/palette.png` (16 x 256) | Fills are grey levels in steps of 17: grey / 17 is the column, the cat's palette index is the row. |

## How it is built

1. `tools/build_cat_art.py` flattens each part frame to polygons (even-odd loops with a colour column, a clip index or a texture reference) and writes `cat_art.bin` (format in its docstring). `tests/test_cat_art.py` checks every offset leads to a well formed frame.
2. `src/cat_portrait.cpp` parses the file and rasterizes with 4 sub-rows of coverage per pixel (about 2 ms at 256 px). `tests/cat_portrait_tests.cpp` builds synthetic files in memory (`tests/portrait_fixture.hpp`), so it needs no game install.
3. `src/cat_details.cpp` reads a live cat's art ids: 14 part records from `+0x8C`, stride `0x54`, slot code at `+0`, part id at `+4`, per-part texture id at `+8`, fur texture at `+0x78`. Records whose slot code is not what the game's reader expects mark the art invalid, and the card falls back.
4. `src/cat_card.inl` keeps one texture per distinct look (16 most recent) and puts the mutation tier markers on the matching body parts. `src/mod.cpp` uploads the pixels as an OpenGL texture.

## Unverified (check in game)

- **Palette row.** The offset `+0x7C` is a guess. A wrong row only changes the colours. The DLL logs the first six looks (`Cat portrait drawn: ... words 0x78..0x88 ...`) to `RoomCatList.log`, so the real offset can be found by comparing those words with what the game draws.
- Left and right assignment for leg and arm pairs, and brow placement (drawn at the eye anchor).
- Engine extras that are skipped: class palette, scars, item layers, blink states, gradient fills (a mid stop is used).
- Offsets break on game updates, like the other pinned ones; the fallback covers that.

## Reproduce

```powershell
$env:ROOMCAT_GAME_DIR='D:\SteamLibrary\steamapps\common\Mewgenics'
.\build.cmd
build\panel_input_tests.exe --ui-preview
```

The preview writes `build/ui-theme-card-en.ppm` and the donation preview with portraits. `tools/cat_portrait_spike.py` is the original Python renderer, kept as the reference.
