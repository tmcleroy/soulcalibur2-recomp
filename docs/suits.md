# Suits and the fighters' picture

Two separate things. The second needs nothing of the first.

## Making them (players)

You need your own disc of *Dead or Alive Xtreme Beach Volleyball* (USA, Xbox), as a disc image (.iso) or its files in a
folder, and Soulcalibur II (USA) already chosen on the launcher's Game page.

1. Open the launcher's **Suits** page and choose the disc (or drop it on the window).
2. Press **Make a few** for two suits a fighter, in a few minutes, or **Make all** for all 976: one to several
   hours, by the computer, with about 6 GB free. It can be stopped; the next build goes on from there, also
   after an update.
3. Play. RB on character select lists a fighter's suits; the right stick changes them in a fight.

To go without them for a while: in-game menu, Costume, **Turn swimsuits off**. To remove them for good: delete the
`suits` folder in the player's folder. Link and Heihachi (the Guest page) work beside them, in either order.
There is no Suits page on Android, nor in a build without the program that makes them (`suitmaker/`, from `tools/suits`).

## Suits (USA disc)

With `--suits FILE` (a root.olk with room for suits) and a `suits.pack` beside FILE, a fighter named in the pack has any number of
suits (`runtime/sc2_suits.cpp`). Both files are made by `tools/suits` from the player's own discs; nothing of
either game is in this repository. Without a pack there is no Costume tab, no list on character select and no
change to the game's outfits.

- **Off switch**: menu, Costume, **Turn swimsuits off** (`[suits] on=0` in settings.ini). Every fighter is in the
  game's own outfits at once, and RB and the right stick do what they did. The choices, favorites and colors are kept.
- Character select: RB (or Q) lists a fighter's suits. In a fight the right stick goes through them, held it
  runs, and its click makes a favorite. The newest 12 favorites are also outfits under the outfit button.
  Picked while the fighters speak (the intro, after a round), a suit is put on as the next round is called.
- **Favorites only** (menu, Costume; `[suits] favourites_only=1`): RB's list and the right stick go through a fighter's
  favorites alone, or every suit for one with none.
- **Not online**: the copy of the game that plays a match leaves the suits out, so both sides hold the same.
  After a match they are back when the game is started again.
- **Not with the European disc**: never tried there, so not loaded.

| File | What |
| --- | --- |
| `sc2_suits.cpp` | the pack, the choices, the lists, which row of root.olk is loaded |
| `sc2_straps.c` | straps, skirts, fringes and shoulders worked out from the posed skin, from blocks in the suit's own model |
| `sc2_cloth.cpp` | the cloth's colors |
| `sc2_fit.c` | tests: `SC2_FIT_MAP` colors the skin by its distance to the cloth |
| `tools/outfit_icons.py` | part of a lift: select-screen icons for outfits past the cell's own |

Tests' own switches: `SC2_FIT_MAP`, `SC2_POSE_DUMP`, `SC2_SUITS_EVERY`, `SC2_SUITS_STICK`.

## The fighters' picture (both discs, with or without suits)

In Graphics, all off by default. Off is the Xbox's picture. Only what is drawn changes, never the game's own state.

- **Skin shading**: skin lit per pixel, with a soft shadow edge and a sheen (`recomp_d3d_skin`, shared runtime).
- **Contact shadows**: darker where things are close together (`recomp_d3d_occlusion`, shared runtime).
- **Polygon smoothing**: each polygon drawn as 4 or 16 and rounded (`sc2_mesh.c`).
- **Chest movement** and **Chest size**: Taki, Sophitia, Cassandra, Xianghua, Mina, Ivy, Astaroth and Berserker,
  in the costumes the game moves them in (`chest_joint` in `sc2_hooks.c` lists their joints). A match
  online always uses the game's own.
