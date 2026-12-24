/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The wardrobe (sc2_suits.h).

   suits.pack, little-endian: "SC2SUIT1", u32 suits, u32 fighters, u32 picture width, u32 picture height; a Fighter for
   each; a Suit for each. A costume in root.olk's /4 is a numbered pack whose first part is the model and whose others
   (textures of the select screens, motions) are the fighter's own: suits.pack has each suit's model, and those others
   once a fighter.

   The game's file has, for each such fighter, rows past /4's own tagged 0x5357ccnn (character, outfit), all of one
   size: places a suit is written to when the game is about to load that outfit (0x47440, sc2_hooks.c). So the
   directory the game read as it started stays true whatever the player chooses. */
#include "sc2_suits.h"
#include "sc2_fit.h"

#include "../recomp-common/settings.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

extern "C" {
#include "input_model.h"
#include "runtime.h"
}
#include "sc2_fighter.h"
#include "sc2_hooks.h"
#include "sc2_training.h"

extern "C" int sc2_free_camera_flying(void); /* (free_camera_adapter.c) */

namespace sc2 {
namespace {

constexpr uint32_t kProfiles = 0x0019d438u, kCellOf = 0x0017a7c8u, kGrid = 0x0017a390u; /* (sc2_guest.cpp) */
constexpr uint32_t kDiscRows = 982u, kOutfits = 16u, kPart = 0x80u;

struct FighterRecord {
    char name[16];
    uint32_t character, parts;
    uint64_t rest;
    uint32_t rest_size, zero;
};
struct SuitRecord {
    uint32_t fighter, number;
    uint64_t model, picture;
    uint32_t model_size, zero;
    char name[32];
};
static_assert(sizeof(FighterRecord) == 40 && sizeof(SuitRecord) == 64, "suits.pack's records");

struct Suit {
    int number;
    std::string name;
    uint64_t model, picture;
    uint32_t model_size;
    std::vector<uint32_t> pixels;
    bool read = false;
};
struct Place {
    uint32_t row = 0, size = 0;
    uint64_t at = 0;
    int holds = -1; /* (the suit written there by this run) */
};
struct Fighter {
    unsigned changes = 0; /* (suits put on this run) */
    std::string name, key;
    uint32_t character, parts, rest_size;
    uint64_t rest;
    int16_t own = 0; /* (how many outfits the game has) */
    std::vector<Suit> suits;
    size_t worn = 0;
    std::vector<size_t> favourites; /* (by number) */
    Place places[kOutfits];
};

std::vector<Fighter> fighters;
std::string pack_path, olk_path, settings;
uint32_t picture_width, picture_height;

template <typename T> T Get(uint32_t address)
{
    T value;
    std::memcpy(&value, recomp_memory(address, sizeof value), sizeof value);
    return value;
}
template <typename T> void Put(uint32_t address, T value) { std::memcpy(recomp_memory(address, sizeof value), &value, sizeof value); }

struct File {
    std::FILE *f;
    File(const std::string &path, const char *mode) : f(std::fopen(path.c_str(), mode)) {}
    ~File() { if (f) std::fclose(f); }
    bool Seek(uint64_t at)
    {
#ifdef _WIN32
        return f && _fseeki64(f, static_cast<long long>(at), SEEK_SET) == 0;
#else
        return f && fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
    }
    bool Read(uint64_t at, void *to, size_t size) { return Seek(at) && std::fread(to, 1, size, f) == size; }
    bool Write(uint64_t at, const void *from, size_t size) { return Seek(at) && std::fwrite(from, 1, size, f) == size; }
};

/* The game's counts: the profile's and the select cell's, unless another fighter has the cell */
void SetCount(const Fighter &fighter)
{
    const int16_t count = static_cast<int16_t>(fighter.own + 1 + static_cast<int>(fighter.favourites.size()));
    const uint32_t cell = kGrid + 36u * Get<uint8_t>(kCellOf + fighter.character);
    Put<int16_t>(kProfiles + 0xf8u * fighter.character + 0x8au, count);
    if (Get<int16_t>(cell) == static_cast<int16_t>(fighter.character)) Put<int16_t>(cell + 2u, count);
}

void Keep(const Fighter &fighter)
{
    if (settings.empty()) return;
    std::string list;
    for (size_t suit : fighter.favourites) list += (list.empty() ? "" : ",") + std::to_string(fighter.suits[suit].number);
    recomp::Ini ini(settings);
    ini.load();
    ini.set("suits", fighter.key, std::to_string(fighter.suits[fighter.worn].number));
    ini.set("suits", fighter.key + "_favourites", list);
    ini.save();
}

int SuitOf(const Fighter &fighter, int number)
{
    for (size_t i = 0; i < fighter.suits.size(); ++i)
        if (fighter.suits[i].number == number) return static_cast<int>(i);
    return -1;
}

bool ReadPack()
{
    File pack(pack_path, "rb");
    char magic[8];
    uint32_t head[4];
    if (!pack.Read(0, magic, 8) || std::memcmp(magic, "SC2SUIT1", 8) != 0 || !pack.Read(8, head, 16) || head[1] == 0u ||
        head[1] > 8u || head[0] > 65536u || head[2] == 0u || head[2] > 1024u || head[3] == 0u || head[3] > 1024u)
        return false;
    picture_width = head[2];
    picture_height = head[3];
    std::vector<FighterRecord> who(head[1]);
    std::vector<SuitRecord> suits(head[0]);
    if (!pack.Read(24, who.data(), who.size() * sizeof who[0]) ||
        (!suits.empty() && !pack.Read(24 + who.size() * sizeof who[0], suits.data(), suits.size() * sizeof suits[0])))
        return false;
    for (const FighterRecord &one : who) {
        if (one.character > 32u || one.parts == 0u || one.parts > 28u || one.rest_size > 0x400000u) return false;
        Fighter fighter;
        fighter.name.assign(one.name, strnlen(one.name, sizeof one.name));
        fighter.key = fighter.name;
        for (char &c : fighter.key) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        fighter.character = one.character;
        fighter.parts = one.parts;
        fighter.rest = one.rest;
        fighter.rest_size = one.rest_size;
        fighters.push_back(std::move(fighter));
    }
    for (const SuitRecord &one : suits) {
        if (one.fighter >= fighters.size() || one.model_size > 0x400000u) return false;
        Suit suit;
        suit.number = static_cast<int>(one.number);
        suit.name.assign(one.name, strnlen(one.name, sizeof one.name));
        suit.model = one.model;
        suit.picture = one.picture;
        suit.model_size = one.model_size;
        fighters[one.fighter].suits.push_back(std::move(suit));
    }
    return true;
}

/* The places for them in the game's file */
bool FindPlaces()
{
    File olk(olk_path, "rb");
    uint32_t head[8], entry[4];
    if (!olk.Read(0, head, 32) || !olk.Read(0x20u + 16u * 4u, entry, 16)) return false;
    const uint64_t base = uint64_t(head[4]) + entry[0];
    if (!olk.Read(base, head, 32)) return false;
    for (uint32_t row = kDiscRows; row < head[0]; ++row) {
        if (!olk.Read(base + 0x20u + 16u * row, entry, 16)) return false;
        const uint32_t character = entry[3] >> 8 & 0xffu, outfit = entry[3] & 0xffu;
        if (entry[3] >> 16 != 0x5357u || outfit >= kOutfits) continue;
        for (Fighter &fighter : fighters)
            if (fighter.character == character) {
                Place &place = fighter.places[outfit];
                place.row = row;
                place.size = entry[1];
                place.at = base + head[4] + entry[0];
            }
    }
    return true;
}

/* The suit's costume put in the place */
bool Fill(const Fighter &fighter, Place &place, size_t suit)
{
    if (place.row == 0u) return false;
    if (place.holds == static_cast<int>(suit)) return true;
    const Suit &one = fighter.suits[suit];
    const uint32_t model = (one.model_size + kPart - 1u) / kPart * kPart, size = kPart + model + fighter.rest_size;
    if (size > place.size) {
        std::fprintf(stderr, "recomp sc2: suit %d of %s is too large (%u of %u)\n", one.number, fighter.name.c_str(), size, place.size);
        return false;
    }
    std::vector<uint8_t> costume(size);
    std::vector<uint32_t> ends(fighter.parts), head(3u + fighter.parts); /* (parts: those after the model) */
    File pack(pack_path, "rb");
    if (!pack.Read(fighter.rest, ends.data(), 4u * ends.size()) ||
        !pack.Read(fighter.rest + 4u * ends.size(), &costume[kPart + model], fighter.rest_size) ||
        !pack.Read(one.model, &costume[kPart], one.model_size))
        return false;
    /* (the count, where each part starts, where the last ends) */
    head[0] = fighter.parts + 1u;
    head[1] = kPart;
    head[2] = kPart + model;
    for (uint32_t i = 0; i < fighter.parts; ++i) head[3u + i] = kPart + model + ends[i];
    std::memcpy(costume.data(), head.data(), 4u * head.size());
    place.holds = -1;
    File olk(olk_path, "r+b");
    if (!olk.Write(place.at, costume.data(), costume.size()) || std::fflush(olk.f) != 0) return false;
    place.holds = static_cast<int>(suit);
    std::fprintf(stderr, "recomp sc2: %s's suit %d put in the game's file for outfit %d\n", fighter.name.c_str(), one.number,
        static_cast<int>(&place - fighter.places) + 1);
    return true;
}

Fighter *Of(uint32_t character)
{
    for (Fighter &fighter : fighters)
        if (fighter.character == character) return &fighter;
    return nullptr;
}

} // namespace

void LoadSuits(const std::string &root_olk, const std::string &settings_path)
{
    olk_path = root_olk;
    settings = settings_path;
    pack_path = (std::filesystem::u8path(root_olk).parent_path() / "suits.pack").u8string();
    std::error_code fault;
    if (!std::filesystem::is_regular_file(std::filesystem::u8path(pack_path), fault)) return;
    const bool read = ReadPack() && FindPlaces();
    fighters.erase(std::remove_if(fighters.begin(), fighters.end(),
        [&](const Fighter &one) { return !read || one.suits.empty() || one.places[0].row == 0u; }), fighters.end());
    if (fighters.empty()) {
        std::fprintf(stderr, "recomp sc2: %s has no suits this game's file has places for\n", pack_path.c_str());
        return;
    }
    recomp::Ini ini(settings);
    if (!settings.empty()) ini.load();
    for (Fighter &fighter : fighters) {
        fighter.own = Get<int16_t>(kProfiles + 0xf8u * fighter.character + 0x8au);
        const int worn = SuitOf(fighter, std::atoi(ini.get("suits", fighter.key).c_str()));
        fighter.worn = worn < 0 ? 0u : static_cast<size_t>(worn);
        const std::string list = ini.get("suits", fighter.key + "_favourites");
        for (size_t at = 0; at < list.size() && fighter.favourites.size() < kMostFavourites;) {
            const size_t comma = std::min(list.find(',', at), list.size());
            const int suit = SuitOf(fighter, std::atoi(list.substr(at, comma - at).c_str()));
            if (suit >= 0) fighter.favourites.push_back(static_cast<size_t>(suit));
            at = comma + 1;
        }
        std::sort(fighter.favourites.begin(), fighter.favourites.end());
        fighter.favourites.erase(std::unique(fighter.favourites.begin(), fighter.favourites.end()), fighter.favourites.end());
        SetCount(fighter);
        std::fprintf(stderr, "recomp sc2: %s has %zu suits, %zu of them favourites\n", fighter.name.c_str(),
            fighter.suits.size(), fighter.favourites.size());
    }
}

bool HaveSuits() { return !fighters.empty(); }
size_t SuitFighters() { return fighters.size(); }
const std::string &SuitFighterName(size_t fighter) { return fighters[fighter].name; }
size_t SuitCount(size_t fighter) { return fighters[fighter].suits.size(); }
int SuitNumber(size_t fighter, size_t suit) { return fighters[fighter].suits[suit].number; }
const std::string &SuitName(size_t fighter, size_t suit) { return fighters[fighter].suits[suit].name; }
int SuitPictureWidth() { return static_cast<int>(picture_width); }
int SuitPictureHeight() { return static_cast<int>(picture_height); }
size_t SuitWorn(size_t fighter) { return fighters[fighter].worn; }
size_t SuitFavourites(size_t fighter) { return fighters[fighter].favourites.size(); }

const std::vector<uint32_t> &SuitPicture(size_t fighter, size_t suit)
{
    Suit &one = fighters[fighter].suits[suit];
    if (!one.read) {
        one.read = true;
        std::vector<uint16_t> raw(static_cast<size_t>(picture_width) * picture_height); /* (5:6:5, red highest) */
        File pack(pack_path, "rb");
        if (pack.Read(one.picture, raw.data(), 2u * raw.size())) {
            one.pixels.resize(raw.size());
            for (size_t i = 0; i < raw.size(); ++i) {
                const uint32_t r = raw[i] >> 11, g = raw[i] >> 5 & 63u, b = raw[i] & 31u;
                one.pixels[i] = 0xFF000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
            }
        }
    }
    return one.pixels;
}

int SuitOutfit(size_t fighter, size_t suit)
{
    const Fighter &one = fighters[fighter];
    const auto at = std::find(one.favourites.begin(), one.favourites.end(), suit);
    return at == one.favourites.end() ? 0 : one.own + 1 + static_cast<int>(at - one.favourites.begin());
}

void WearSuit(size_t fighter, size_t suit)
{
    if (fighters[fighter].worn == suit) return;
    fighters[fighter].worn = suit;
    ++fighters[fighter].changes;
    Keep(fighters[fighter]);
}

bool MarkSuit(size_t fighter, size_t suit, bool favourite)
{
    Fighter &one = fighters[fighter];
    const auto at = std::lower_bound(one.favourites.begin(), one.favourites.end(), suit);
    const bool is = at != one.favourites.end() && *at == suit;
    if (is == favourite) return true;
    if (favourite && one.favourites.size() >= kMostFavourites) return false;
    if (favourite) one.favourites.insert(at, suit);
    else one.favourites.erase(at);
    SetCount(one);
    Keep(one);
    return true;
}

/* Character select's chooser */
namespace {

enum : uint32_t { kScene = 0x00398700u, kCharacterSelect = 10u, kFight = 7u };
enum : uint32_t { kLoadAgain = 1u, kLoaded = 5u }; /* (a fighter's +0x4cf0: where its loader, 0x4C8C0, is) */
enum : uint16_t { kUp = 1u, kDown = 2u, kLeft = 4u, kRight = 8u };
enum : unsigned { kAccept = 0x10u, kCancel = 0x20u, kMark = 0x40u, kOpen = 0x80u };

struct Chooser {
    bool open = false;
    uint32_t port = 0u;    /* (whose controls it takes) */
    size_t before = 0;     /* (worn as it opened: B puts it back on) */
    uint32_t character = 0u;
} choosers[2]; /* (by the fighter's side) */
struct PortState {
    unsigned held = 0u, frames = 0u;
    bool swallow = false;  /* (what closed it is not the game's until let go) */
} ports[2];
bool outfit_first[2];      /* (sc2_suits_changed: to the worn one from another outfit) */
unsigned loaded[2];        /* (Fighter::changes as each side's was loaded) */
uint32_t loaded_as[2];
bool reloading[2];         /* (sc2_suits_fight: its costume's load was started again) */
bool played[2];            /* (whose controls were used on this character select) */
bool chosen[2];            /* (whose fighter is chosen: A given to its cursor, until B) */

uint32_t SideCharacter(int side)
{
    return Get<uint16_t>(SC2_FIGHTER_RECORD + static_cast<uint32_t>(side) * SC2_FIGHTER_STRIDE + 0x62u);
}

/* The side's fighter, if it is on character select and has suits */
Fighter *SideFighter(int side)
{
    if (fighters.empty() || sc2_net_live || Get<uint32_t>(kScene) != kCharacterSelect) return nullptr;
    const uint32_t state = Get<uint32_t>(SC2_FIGHTER_RECORD + static_cast<uint32_t>(side) * SC2_FIGHTER_STRIDE + SC2_FIGHTER_FIELD(0x4cf0u));
    return state == 0u ? nullptr : Of(SideCharacter(side));
}

unsigned Buttons(const RecompInputGamepad &pad)
{
    enum { A, B, X, Y, Black, White };
    const auto down = [&](int button) { return pad.analog_buttons[button] > 0x40u; };
    unsigned now = pad.buttons & 0xfu;
    if (pad.thumb_ly > 16000) now |= kUp;
    if (pad.thumb_ly < -16000) now |= kDown;
    if (pad.thumb_lx < -16000) now |= kLeft;
    if (pad.thumb_lx > 16000) now |= kRight;
    if (down(A)) now |= kAccept;
    if (down(B)) now |= kCancel;
    if (down(X)) now |= kMark;
    if (down(White)) now |= kOpen;
    return now;
}

/* The side's fighter, if a fight is on and it has suits */
Fighter *FightFighter(int side)
{
    if (fighters.empty() || sc2_net_live || Get<uint32_t>(kScene) != kFight) return nullptr;
    return Of(SideCharacter(side));
}

/* The right stick in a fight: a push of it is one suit on or back, held it goes on */
void FightStick(uint32_t port, const RecompInputGamepad &pad)
{
    static unsigned held[2], frames[2];
    int x = pad.thumb_rx, y = pad.thumb_ry;
    /* (tests: SC2_SUITS_STICK=N, a push right, then down, every N reads) */
    static const char *const push = std::getenv("SC2_SUITS_STICK");
    static unsigned reads;
    if (push && port == 0u) {
        const unsigned every = static_cast<unsigned>(std::max(20, std::atoi(push))), turn = reads++;
        if (turn % every < 10u) (turn / every % 2u ? y : x) = turn / every % 2u ? -32000 : 32000;
    }
    unsigned now = 0u;
    if (std::abs(x) > 24000 && std::abs(x) > 2 * std::abs(y)) now = x > 0 ? kRight : kLeft;
    else if (std::abs(y) > 24000 && std::abs(y) > 2 * std::abs(x)) now = y > 0 ? kUp : kDown;
    frames[port] = now == held[port] ? frames[port] + 1u : 0u;
    held[port] = now;
    if (now == 0u || frames[port] % 40u != 0u) return;
    const int side = static_cast<int>(now & (kLeft | kRight) ? port : 1u - port);
    const Fighter *fighter = FightFighter(side);
    if (!fighter) return;
    const size_t count = fighter->suits.size();
    outfit_first[side] = true;
    const size_t suit = (fighter->worn + (now & (kRight | kDown) ? 1u : count - 1u)) % count;
    WearSuit(static_cast<size_t>(fighter - fighters.data()), suit);
    const std::string text = fighter->name + ": " + fighter->suits[suit].name + "  (" + std::to_string(suit + 1u) + "/" +
        std::to_string(count) + ")";
    TrainingNote(text.c_str());
}

void Open(int side, uint32_t port)
{
    Fighter *fighter = SideFighter(side);
    if (!fighter) return;
    choosers[side] = {true, port, fighter->worn, SideCharacter(side)};
    outfit_first[side] = true;
    std::fprintf(stderr, "recomp sc2: suits open for player %d (%s)\n", side + 1, fighter->name.c_str());
}

} // namespace

bool SuitsPad(uint32_t port, RecompInputGamepad *gamepad, bool sampled)
{
    if (port >= 2u || !sampled || fighters.empty()) return sampled;
    if (port == 0u) sc2_fit_pad((gamepad->buttons & 0xe0u) == 0xe0u);   /* (Back and both sticks pressed in) */
    if (Get<uint32_t>(kScene) == kFight && !sc2_free_camera_flying()) FightStick(port, *gamepad);
    PortState &state = ports[port];
    const unsigned now = Buttons(*gamepad), pressed = now & ~state.held;
    state.frames = now == state.held ? state.frames + 1u : 0u;
    state.held = now;
    /* (held: again after 24 reads, then every 5) */
    const unsigned step = pressed | (state.frames >= 24u && (state.frames - 24u) % 5u == 0u ? now & 0xfu : 0u);

    if (Get<uint32_t>(kScene) != kCharacterSelect) played[0] = played[1] = chosen[0] = chosen[1] = false;
    else if (now != 0u) played[port] = true;
    if ((pressed & kCancel) && !choosers[0].open && !choosers[1].open) chosen[port] = false;
    int side = -1;
    for (int i = 0; i < 2; ++i) {
        Chooser &one = choosers[i];
        const Fighter *fighter = one.open ? SideFighter(i) : nullptr;
        if (one.open && (!fighter || SideCharacter(i) != one.character)) one.open = false;
        if (one.open && one.port == port) side = i;
    }
    if (side < 0) {
        if (state.swallow && now == 0u) state.swallow = false;
        if (pressed & kOpen) {
            /* the player's own fighter; or the other side's, when that is the one this player is choosing now (Practice's
               opponent, the player's own chosen already) or the only one with suits */
            const int mine = static_cast<int>(port);
            const int own = chosen[mine] && !chosen[1 - mine] && !played[1 - mine] ? 1 - mine : mine, other = 1 - own;
            if (SideFighter(own) && !choosers[own].open) Open(own, port);
            else if (SideFighter(other) && !choosers[other].open) Open(other, port);
            else return sampled;
            state.swallow = true;
        }
        if (state.swallow) *gamepad = RecompInputGamepad{};
        return sampled;
    }

    Fighter &fighter = *SideFighter(side);
    const size_t which = static_cast<size_t>(&fighter - fighters.data()), count = fighter.suits.size();
    state.swallow = true;
    *gamepad = RecompInputGamepad{};
    if (pressed & (kAccept | kOpen)) choosers[side].open = false;
    if (pressed & kCancel) {
        WearSuit(which, choosers[side].before);
        choosers[side].open = false;
    }
    if (pressed & kMark) MarkSuit(which, fighter.worn, SuitOutfit(which, fighter.worn) == 0);
    if (step & kUp) WearSuit(which, (fighter.worn + count - 1u) % count);
    if (step & kDown) WearSuit(which, (fighter.worn + 1u) % count);
    if ((pressed & (kLeft | kRight)) && !choosers[1 - side].open && SideFighter(1 - side)) {
        choosers[side].open = false;
        Open(1 - side, port);
    }
    return sampled;
}

bool WearSuitNow(size_t fighter, size_t suit)
{
    bool here = false, worn = false;
    for (int side = 0; side < 2; ++side) {
        if (FightFighter(side) != &fighters[fighter]) continue;
        here = true;
        if (Get<uint16_t>(SC2_FIGHTER_RECORD + static_cast<uint32_t>(side) * SC2_FIGHTER_STRIDE + 0x64u) == 0u) worn = true;
    }
    WearSuit(fighter, suit);
    /* (on another outfit: the first of them puts the suit on) */
    for (int side = 0; here && !worn && side < 2; ++side) {
        if (FightFighter(side) != &fighters[fighter]) continue;
        outfit_first[side] = worn = true;
    }
    return here;
}

bool SuitsPanel(int player, SuitsList &list, std::string &hint)
{
    const Fighter *fighter = SideFighter(player);
    if (!fighter) return false;
    const Chooser &one = choosers[player];
    hint = fighter->name + ": " + std::to_string(fighter->suits.size()) + (fighter->suits.size() == 1u ? " suit" : " suits");
    if (!one.open) return true;
    const int count = static_cast<int>(fighter->suits.size()), worn = static_cast<int>(fighter->worn);
    const int rows = std::min(count, static_cast<int>(SuitsList::kRows));
    const int first = std::max(0, std::min(worn - rows / 2, count - rows));
    list.rows = rows;
    list.at = worn - first;
    list.title = fighter->name + "  " + std::to_string(worn + 1) + "/" + std::to_string(count);
    for (int i = 0; i < rows; ++i) {
        const size_t suit = static_cast<size_t>(first + i);
        list.row[i] = fighter->suits[suit].name;
        list.favourite[i] = std::find(fighter->favourites.begin(), fighter->favourites.end(), suit) != fighter->favourites.end();
    }
    list.foot = "A keep   B put back   X favorite";
    return true;
}

} // namespace sc2

extern "C" void sc2_suits_cursor_pressed(uint32_t player, uint32_t pressed)
{
    if (player < 2u && pressed != 0u) sc2::chosen[player] = (pressed & 0x40u) != 0u;
}

extern "C" int sc2_suits_character(uint32_t character)
{
    return sc2::Of(character) != nullptr;
}

/* Outfits: 0 the suit worn; the game's own from 1; the favourites; then the game's first, and it too for one past the
   last (a favourite taken away while the select screen was on it). */
extern "C" uint32_t sc2_suits_row(uint32_t character, uint32_t *outfit)
{
    using namespace sc2;
    Fighter *fighter = Of(character);
    if (!fighter) return 0u;
    const uint32_t own = static_cast<uint32_t>(fighter->own), asked = *outfit;
    if (asked != 0u && asked < own) return 0u;
    size_t suit = fighter->worn;
    if (asked != 0u) {
        if (asked - own >= fighter->favourites.size()) {
            *outfit = 0u;
            return 0u;
        }
        suit = fighter->favourites[asked - own];
    }
    Place &place = fighter->places[asked];
    if (Fill(*fighter, place, suit)) return place.row;
    std::fprintf(stderr, "recomp sc2: suit %d of %s could not be put in the game's file\n", fighter->suits[suit].number, fighter->name.c_str());
    *outfit = 0u;
    return 0u;
}

extern "C" int sc2_suits_changed(uint32_t player, uint32_t character, uint32_t *outfit)
{
    using namespace sc2;
    const Fighter *fighter = Of(character);
    if (!fighter || player >= 2u) return 0;
    if (outfit_first[player]) {
        outfit_first[player] = false;
        *outfit = 0u;
    }
    const bool changed = loaded_as[player] == character && loaded[player] != fighter->changes && *outfit == 0u;
    loaded_as[player] = character;
    loaded[player] = fighter->changes;
    return changed;
}

extern "C" void sc2_suits_fight(uint32_t record)
{
    using namespace sc2;
    const uint32_t player = (record - SC2_FIGHTER_RECORD) / SC2_FIGHTER_STRIDE, state = record + SC2_FIGHTER_FIELD(0x4cf0u);
    if (player >= 2u || !FightFighter(static_cast<int>(player)) || Get<uint32_t>(state) != kLoaded) return;
    if (reloading[player]) {
        reloading[player] = false;
        std::fprintf(stderr, "recomp sc2: player %u's suit is on\n", player + 1u);
    }
    /* (tests: SC2_SUITS_EVERY=N, the next suit every N frames) */
    static const char *const every = std::getenv("SC2_SUITS_EVERY");
    static uint32_t frames;
    if (every && player == 0u && ++frames % static_cast<uint32_t>(std::max(1, std::atoi(every))) == 0u) {
        const Fighter *fighter = FightFighter(0);
        outfit_first[0] = true;
        WearSuit(static_cast<size_t>(fighter - fighters.data()), (fighter->worn + 1u) % fighter->suits.size());
    }
    const uint32_t before = Get<uint16_t>(record + 0x64u);
    uint32_t outfit = before;
    const bool changed = sc2_suits_changed(player, SideCharacter(static_cast<int>(player)), &outfit) != 0;
    if (outfit != before) *reinterpret_cast<uint16_t *>(recomp_memory(record + 0x64u, 2u)) = 0u;
    if (!changed && outfit == before) return;
    *recomp_memory_u32(state) = kLoadAgain;
    reloading[player] = true;
}
