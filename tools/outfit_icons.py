# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the lifted code ask sc2_outfit_icon (runtime/sc2_guest.cpp) for the select cell's icons, for characters with
more outfits than the cell has icons. Part of a lift (tools/build_game.py lift); changes private/program only."""
import re
import sys

WHERE = {0x6A6E0: 4, 0x6E030: 1, 0x6F590: 2, 0x703C0: 1, 0x70530: 5, 0x72840: 1, 0x731D0: 1}   # function: its reads
READ = re.compile(r"MEM8\(((?:e[a-z]{2} \+ e[a-z]{2}(?: \* 4)?) \+ (8|0x10))\)")


def patch(generated):
    """Every read in WHERE, in the C files of `generated`, as just lifted; stops if one isn't there."""
    left = dict(WHERE)
    for path in sorted(generated.glob("recomp_[0-9]*.c")):
        text, changed = path.read_text(), False
        for start in list(left):
            at = text.find("void sub_%08X(void)\n{" % start)
            if at < 0:
                continue
            end = text.index("\n}\n", at)
            body, n = READ.subn(lambda m: "MEM8(sc2_outfit_icon(%s, %du))" % (m[1], int(m[2], 0)), text[at:end])
            if n != left[start]:
                sys.exit("sub_%08X: %d icon reads, not %d" % (start, n, left[start]))
            text, changed = text[:at] + body + text[end:], True
            del left[start]
        if changed:
            first = text.index("\nvoid ")
            path.write_text(text[:first] + "\nextern uint32_t sc2_outfit_icon(uint32_t address, uint32_t first);" + text[first:])
    if left:
        sys.exit("outfit icons: not lifted: %s" % ", ".join("sub_%08X" % start for start in left))
