/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur III's stages on SC2's stage select, from the player's SC3 disc (PlayStation 2, USA): each a version of
   one of the select's ten one-version cells (runtime/sc2_sc3_stages.c), its model, collision and sounds converted
   into an SC2 stage pack after the disc's /3 entries, its picture (SC3's own unlock picture, or the stage drawn) in
   SC2's frame with its name at the end of the select's bank (/2/10), its music an ADX stream from SC3's BGM.AFS in an
   AFS archive beside the guests' file. The port of the converter scripts (docs/guests.md). */
#ifndef SC2_GUEST_SC3_H
#define SC2_GUEST_SC3_H
#include "discs.h"
#include <functional>
#include <string>
#include <vector>
namespace guest {
/* The SC3 disc's program (Soulcalibur III, USA) */
constexpr const char *SC3_ID = "SLUS_212.16";
/* The disc's ROOT.OLK size (a ROOT.OLK given itself is known by it) */
constexpr uint64_t SC3_ROOT_SIZE = 1738813440u;
/* The SC3 disc (its image, or its ROOT.OLK with BGM.AFS beside): throws Error when the file is not it. */
DiscFile open_sc3_root(const std::string &path);
/* Whether a file is the SC3 disc or its ROOT.OLK (without reading more than its head) */
bool is_sc3_disc(const std::string &path);
/* SC2's /3 entries on the Xbox disc (the US and the European disc have the same): the SC3 stages' 7 entries each
   follow (the pack, then the cell's own stage's +1..+6) */
constexpr uint32_t SC3_FIRST_ENTRY = 404;
/* How many stages: steps for a progress bar (one a stage, and one for the pictures) */
uint32_t sc3_stage_count();
/* Adds the stages: select_bank is /2/10's part 0 (the select's pictures; the European disc's has 6 more before the
   stages'), e3 and t3 the /3 entries and their times; music gets each stage's ADX stream, in the stages' order. */
void add_sc3_stages(const DiscFile &sc3, Bytes &select_bank, std::vector<Bytes> &e3, std::vector<uint32_t> &t3,
                    std::vector<Bytes> &music, const std::function<void()> &step, bool european = false);
/* An AFS archive as CRI's bgm.afs: 'AFS\0', the count, each file's (offset, size), then the files at 2 KB steps. */
void write_afs(const std::string &path, const std::vector<Bytes> &files);
} // namespace guest
#endif
