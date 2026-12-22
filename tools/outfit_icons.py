#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the lifted code ask sc2_outfit_icon (runtime/sc2_guest.cpp) for the select cell's icons, for characters with
more outfits than the cell has icons. Run once after a lift, from the repo's root; changes private/program only."""
import json
import re
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import build_game

PROGRAM = build_game.PROGRAM
WHERE = {0x6A6E0: 4, 0x6E030: 1, 0x6F590: 2, 0x703C0: 1, 0x70530: 5, 0x72840: 1, 0x731D0: 1}   # function: its reads
READ = re.compile(r"MEM8\(((?:e[a-z]{2} \+ e[a-z]{2}(?: \* 4)?) \+ (8|0x10))\)")
if __name__ == "__main__":
    for path in sorted((PROGRAM / "generated").glob("recomp_[0-9]*.c")):
        text, changed = path.read_text(), False
        for start, count in WHERE.items():
            at = text.find("void sub_%08X(void)\n{" % start)
            if at < 0:
                continue
            end = text.index("\n}\n", at)
            body, n = READ.subn(lambda m: "MEM8(sc2_outfit_icon(%s, %du))" % (m[1], int(m[2], 0)), text[at:end])
            if "sc2_outfit_icon" in text[at:end]:
                continue
            if n != count:
                sys.exit("sub_%08X: %d icon reads, not %d" % (start, n, count))
            text, changed = text[:at] + body + text[end:], True
        if changed:
            first = text.index("\nvoid ")
            path.write_text(text[:first] + "\nextern uint32_t sc2_outfit_icon(uint32_t address, uint32_t first);" + text[first:])
            print(path.name)
    receipt = json.loads((PROGRAM / "receipt.json").read_text())
    receipt["manifest_sha256"], receipt["ebp_count"] = build_game.program_manifest(PROGRAM / "generated")
    (PROGRAM / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
