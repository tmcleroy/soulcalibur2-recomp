# The suit maker

Makes the suits (`docs/suits.md`) from a player's own two discs: *Dead or Alive Xtreme Beach Volleyball* and Soulcalibur II,
both the USA Xbox releases. The launcher's Suits page runs it, packed; by hand, with Python 3.9 or later, NumPy, Pillow and
a C compiler:

```
python3 tools/suits/make_suits.py --xbv XBV.iso --sc2 SC2.iso --out FOLDER [--who taki,ivy] [--suits 25,160-165]
```

`FOLDER` gets `suits.pack` and `swimsuits-root.olk` (the game's `--suits`). Stopped, it goes on where it was. The same discs
give the same files on one system; another system's differ in the last digits.

- `package.sh`: the packed program for macOS, Linux and Windows. Put it in `private/suitmaker` (macOS, for
  `tools/build_game.py app`), `private/suitmaker-linux` or `private/suitmaker-windows` before `tools/release/`.
- `make_suits.py` (what runs the rest), `mk.py` (one suit on one fighter), `snug.py` (lays it on the skin), `ride.py` and
  `cord.py` (straps), `skirt.py`, `fringe.py`, `writevmx.py` (the model), `swimsuit.py` (the two files the game reads).
- `c/`: reads a suit from the disc (from the DOA3 port, doa3-re). The straps are laid by the game's own `runtime/sc2_straps.c`.
- `suits.pack.gz`: the recipes: where on the disc each piece is, how pieces join, which bones carry them. No bytes of the
  disc are in it: what a recipe shares with the disc is blanked, and read from the player's (`suits.disc.gz`, `fromdisc.py`).
  Changed it? Run `fromdisc.py --check` before committing.
- `suits.list`: which suits there are, and which are one shape in several colors. `suits.tsv`: their names.

## Known faults

- Straps: a kink at the top of the right shoulder on Taki 187 and suits with her strap; up to 1.5 mm of skin can show beside a
  wide strap's corner at the armhole, close up.
- The loose laced cloth at the back of suits 273-282 stretches in the furthest bends.
- Not in DOAXBV for Sophitia's body: 124, 133, 157.
- Taki's 90 keeps her cloth's first light (`writevmx.py`): the later correction is left out there on purpose.
