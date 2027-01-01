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
#include "sc2_cloth.h"
#include "sc2_fit.h"

#include "../recomp-common/settings.h"

#include <SDL3/SDL_gamepad.h>

#include <algorithm>
#include <cmath>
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
#include "sc2_voices.h"

extern "C" float recomp_d3d_cloth[16][4]; /* (d3d_draw_shader.h) */
extern "C" int sc2_free_camera_flying(void); /* (free_camera_adapter.c) */
extern "C" uint64_t recomp_input_host_pad_buttons(void);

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
    ClothColour colour[kClothParts]; /* (sc2_cloth.h) */
};
struct Place {
    uint32_t row = 0, size = 0;
    uint64_t at = 0;
    int holds = -1; /* (the suit written there by this run) */
    bool english = false; /* (and whether with the English voice) */
    int cloth = -1; /* (its place among those told apart: worn_cloth) */
    ClothFacts facts;
};
struct Fighter {
    unsigned changes = 0; /* (suits put on this run) */
    std::string name, key;
    uint32_t character, parts, rest_size;
    uint64_t rest;
    int16_t own = 0; /* (how many outfits the game has) */
    std::vector<Suit> suits;
    size_t worn = 0;
    std::vector<size_t> favourites; /* (as they were added) */
    Place places[kOutfits];
};

std::vector<Fighter> fighters;
struct WornCloth { Fighter *fighter = nullptr; Place *place = nullptr; unsigned used = 0u; } worn_cloth[kClothPlaces];
std::string pack_path, olk_path, settings;
uint32_t picture_width, picture_height;
bool suits_on = true; /* (settings.ini's [suits] on=0: every fighter in the game's own outfits) */
bool favourites_only = false; /* ([suits] favourites_only=1: RB's list and the right stick go through those alone) */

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

/* The favourites under the outfit button: the newest kOutfitFavourites, by number */
std::vector<size_t> Buttoned(const Fighter &fighter)
{
    const auto &all = fighter.favourites;
    std::vector<size_t> few(all.end() - static_cast<std::ptrdiff_t>(std::min(all.size(), kOutfitFavourites)), all.end());
    std::sort(few.begin(), few.end());
    return few;
}

/* What RB's list and the right stick go through, by number: every suit, or with favourites_only a fighter's favourites
   (all of them for one with none) and the suit it is at, which may not be one */
std::vector<size_t> Listed(const Fighter &fighter, size_t at)
{
    std::vector<size_t> list;
    if (favourites_only && !fighter.favourites.empty()) {
        list = fighter.favourites;
        if (std::find(list.begin(), list.end(), at) == list.end()) list.push_back(at);
        std::sort(list.begin(), list.end());
    } else {
        for (size_t suit = 0; suit < fighter.suits.size(); ++suit) list.push_back(suit);
    }
    return list;
}

/* The suit after `at` there, or before it, round the ends */
size_t Next(const Fighter &fighter, size_t at, bool on)
{
    const std::vector<size_t> list = Listed(fighter, at);
    const size_t place = static_cast<size_t>(std::find(list.begin(), list.end(), at) - list.begin());
    return list[(place + (on ? 1u : list.size() - 1u)) % list.size()];
}

/* The game's counts: the profile's and the select cell's, unless another fighter has the cell */
void SetCount(const Fighter &fighter)
{
    const int16_t count = static_cast<int16_t>(suits_on ? fighter.own + 1 + static_cast<int>(std::min(fighter.favourites.size(), kOutfitFavourites)) : fighter.own);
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

/* The colours of the suit in a place, to the draw shader */
void ShowColours(const Fighter &fighter, const Place &place)
{
    if (place.cloth < 0 || place.holds < 0) return;
    for (int part = 0; part < kClothParts; ++part)
        ClothConstants(fighter.suits[static_cast<size_t>(place.holds)].colour[part], place.facts.light[part],
            recomp_d3d_cloth[2 * place.cloth + part]);
}

/* A number among the suits told apart, the one longest not asked for given up: its place is filled again when next used */
void UseCloth(Fighter &fighter, Place &place)
{
    static unsigned uses;
    if (place.cloth < 0) {
        int at = 0;
        for (int i = 1; i < kClothPlaces; ++i) if (worn_cloth[i].used < worn_cloth[at].used) at = i;
        if (worn_cloth[at].place) worn_cloth[at].place->holds = worn_cloth[at].place->cloth = -1;
        worn_cloth[at] = {&fighter, &place, 0u};
        place.cloth = at;
    }
    worn_cloth[place.cloth].used = ++uses;
}

/* settings.ini's [suit_colors]: "taki_220=1,210,80,90;0,0,80,90", the top's mode, hue, saturation and lightness, the bottom's */
void KeepColours(const Fighter &fighter, const Suit &suit)
{
    if (settings.empty()) return;
    std::string text;
    for (const ClothColour &one : suit.colour) {
        char part[48];
        std::snprintf(part, sizeof part, "%s%d,%d,%d,%d", text.empty() ? "" : ";", one.mode, one.hue, one.saturation, one.value);
        text += part;
    }
    recomp::Ini ini(settings);
    ini.load();
    ini.set("suit_colors", fighter.key + "_" + std::to_string(suit.number), text);
    ini.save();
}

void ReadColours(const std::string &text, Suit &suit)
{
    ClothColour read[kClothParts];
    const int count = std::sscanf(text.c_str(), "%d,%d,%d,%d;%d,%d,%d,%d", &read[0].mode, &read[0].hue, &read[0].saturation,
        &read[0].value, &read[1].mode, &read[1].hue, &read[1].saturation, &read[1].value);
    if (count != 8) return;
    for (int part = 0; part < kClothParts; ++part) {
        ClothColour &one = read[part];
        if (one.mode < 0 || one.mode >= kClothModes) continue;
        one.hue = (one.hue % 360 + 360) % 360;
        one.saturation = std::clamp(one.saturation, 0, 100);
        one.value = std::clamp(one.value, 0, 100);
        suit.colour[part] = one;
    }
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

/* The fighter's sounds in a costume: root.olk's /4 has an outfit's English ones in the row kEnglish after it (sc2_voices.c),
   and suits.pack has the Japanese */
constexpr uint32_t kCharacters = 4u, kRows = 0x0019f430u, kEnglish = 8u;
constexpr uint32_t kSounds[] = {4u, 5u, 6u, 12u};

/* `rest`, the parts after the model (each up to its `ends`), with the English sounds in place of the Japanese */
bool EnglishSounds(const Fighter &fighter, std::vector<uint8_t> &rest, std::vector<uint32_t> &ends)
{
    const uint32_t row = static_cast<uint32_t>(Get<int16_t>(kRows + 2u * fighter.character)) + kEnglish;
    std::vector<uint8_t> out, sound(rest.size());
    std::vector<uint32_t> out_ends;
    for (uint32_t i = 0; i < ends.size(); ++i) {
        const uint32_t from = i == 0u ? 0u : ends[i - 1u], part = i + 1u;
        if (from > ends[i] || ends[i] > rest.size()) return false;
        if (std::find(std::begin(kSounds), std::end(kSounds), part) != std::end(kSounds)) {
            const size_t size = sc2_disc_part(kCharacters, row, part, sound.data(), sound.size());
            if (size == 0u) return false;
            out.insert(out.end(), sound.begin(), sound.begin() + static_cast<std::ptrdiff_t>(size));
            out.resize((out.size() + kPart - 1u) / kPart * kPart);
        } else {
            out.insert(out.end(), rest.begin() + from, rest.begin() + ends[i]);
        }
        out_ends.push_back(static_cast<uint32_t>(out.size()));
    }
    rest = std::move(out);
    ends = std::move(out_ends);
    return true;
}

/* The suit's costume put in the place */
bool Fill(Fighter &fighter, Place &place, size_t suit)
{
    if (place.row == 0u) return false;
    UseCloth(fighter, place);
    const bool english = sc2_voices_english(fighter.character) != 0;
    if (place.holds == static_cast<int>(suit) && place.english == english) return true;
    const Suit &one = fighter.suits[suit];
    std::vector<uint8_t> rest(fighter.rest_size);
    std::vector<uint32_t> ends(fighter.parts), head(3u + fighter.parts); /* (parts: those after the model) */
    File pack(pack_path, "rb");
    if (!pack.Read(fighter.rest, ends.data(), 4u * ends.size()) ||
        !pack.Read(fighter.rest + 4u * ends.size(), rest.data(), rest.size()))
        return false;
    if (english && !EnglishSounds(fighter, rest, ends))
        std::fprintf(stderr, "recomp sc2: no English voice for %s's suits\n", fighter.name.c_str());
    const uint32_t model = (one.model_size + kPart - 1u) / kPart * kPart;
    const uint32_t size = kPart + model + static_cast<uint32_t>(rest.size());
    if (size > place.size) {
        std::fprintf(stderr, "recomp sc2: suit %d of %s is too large (%u of %u)\n", one.number, fighter.name.c_str(), size, place.size);
        return false;
    }
    std::vector<uint8_t> costume(size);
    if (!pack.Read(one.model, &costume[kPart], one.model_size)) return false;
    std::copy(rest.begin(), rest.end(), costume.begin() + kPart + model);
    /* (the count, where each part starts, where the last ends) */
    head[0] = fighter.parts + 1u;
    head[1] = kPart;
    head[2] = kPart + model;
    for (uint32_t i = 0; i < fighter.parts; ++i) head[3u + i] = kPart + model + ends[i];
    std::memcpy(costume.data(), head.data(), 4u * head.size());
    if (!TagCloth(&costume[kPart], one.model_size, place.cloth, place.facts))
        std::fprintf(stderr, "recomp sc2: suit %d of %s can't be coloured\n", one.number, fighter.name.c_str());
    place.holds = -1;
    File olk(olk_path, "r+b");
    if (!olk.Write(place.at, costume.data(), costume.size()) || std::fflush(olk.f) != 0) return false;
    place.holds = static_cast<int>(suit);
    place.english = english;
    ShowColours(fighter, place);
    std::fprintf(stderr, "recomp sc2: %s's suit %d put in the game's file for outfit %d\n", fighter.name.c_str(), one.number,
        static_cast<int>(&place - fighter.places) + 1);
    return true;
}

Fighter *Known(uint32_t character)
{
    for (Fighter &fighter : fighters)
        if (fighter.character == character) return &fighter;
    return nullptr;
}
/* (none while the suits are off) */
Fighter *Of(uint32_t character) { return suits_on ? Known(character) : nullptr; }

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
    suits_on = ini.get("suits", "on") != "0";
    favourites_only = ini.get("suits", "favourites_only") == "1";
    for (Fighter &fighter : fighters) {
        fighter.own = Get<int16_t>(kProfiles + 0xf8u * fighter.character + 0x8au);
        const int worn = SuitOf(fighter, std::atoi(ini.get("suits", fighter.key).c_str()));
        fighter.worn = worn < 0 ? 0u : static_cast<size_t>(worn);
        const std::string list = ini.get("suits", fighter.key + "_favourites");
        for (size_t at = 0; at < list.size();) {
            const size_t comma = std::min(list.find(',', at), list.size());
            const int suit = SuitOf(fighter, std::atoi(list.substr(at, comma - at).c_str()));
            if (suit >= 0 && std::find(fighter.favourites.begin(), fighter.favourites.end(), static_cast<size_t>(suit)) == fighter.favourites.end())
                fighter.favourites.push_back(static_cast<size_t>(suit));
            at = comma + 1;
        }
        for (Suit &suit : fighter.suits) ReadColours(ini.get("suit_colors", fighter.key + "_" + std::to_string(suit.number)), suit);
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
    const std::vector<size_t> few = Buttoned(one);
    const auto at = std::find(few.begin(), few.end(), suit);
    return at == few.end() ? 0 : one.own + 1 + static_cast<int>(at - few.begin());
}

bool SuitFavourite(size_t fighter, size_t suit)
{
    const auto &all = fighters[fighter].favourites;
    return std::find(all.begin(), all.end(), suit) != all.end();
}

void WearSuit(size_t fighter, size_t suit)
{
    if (fighters[fighter].worn == suit) return;
    fighters[fighter].worn = suit;
    ++fighters[fighter].changes;
    Keep(fighters[fighter]);
}

void MarkSuit(size_t fighter, size_t suit, bool favourite)
{
    Fighter &one = fighters[fighter];
    const auto at = std::find(one.favourites.begin(), one.favourites.end(), suit);
    if ((at != one.favourites.end()) == favourite) return;
    if (favourite) one.favourites.push_back(suit);
    else one.favourites.erase(at);
    SetCount(one);
    Keep(one);
    std::fprintf(stderr, "recomp sc2: %s's suit %d is %s favourite (%zu)\n", one.name.c_str(), one.suits[suit].number,
        favourite ? "now a" : "no longer a", one.favourites.size());
}

bool SuitsOn() { return suits_on; }

void SetSuitsOn(bool on)
{
    if (on == suits_on) return;
    suits_on = on;
    for (Fighter &fighter : fighters) {
        ++fighter.changes; /* (whoever is shown is dressed again) */
        SetCount(fighter);
    }
    if (settings.empty()) return;
    recomp::Ini ini(settings);
    ini.load();
    ini.set("suits", "on", on ? "1" : "0");
    ini.save();
}

bool SuitFavouritesOnly() { return favourites_only; }

void SetSuitFavouritesOnly(bool only)
{
    if (only == favourites_only) return;
    favourites_only = only;
    if (settings.empty()) return;
    recomp::Ini ini(settings);
    ini.load();
    ini.set("suits", "favourites_only", only ? "1" : "0");
    ini.save();
}

size_t ClearSuitColours()
{
    recomp::Ini ini(settings);
    if (!settings.empty()) ini.load();
    size_t cleared = 0;
    for (Fighter &fighter : fighters) {
        for (Suit &suit : fighter.suits) {
            if (std::all_of(std::begin(suit.colour), std::end(suit.colour), [](const ClothColour &one) { return one == ClothColour{}; })) continue;
            std::fill(std::begin(suit.colour), std::end(suit.colour), ClothColour{});
            ini.set("suit_colors", fighter.key + "_" + std::to_string(suit.number), "");
            ++cleared;
        }
        for (Place &place : fighter.places) ShowColours(fighter, place);
    }
    if (cleared != 0u && !settings.empty()) ini.save();
    return cleared;
}

size_t ClearSuitFavourites()
{
    size_t cleared = 0;
    for (Fighter &fighter : fighters) {
        if (fighter.favourites.empty()) continue;
        cleared += fighter.favourites.size();
        fighter.favourites.clear();
        SetCount(fighter);
        Keep(fighter);
    }
    return cleared;
}

/* Character select's chooser */
namespace {

enum : uint32_t { kScene = 0x00398700u, kCharacterSelect = 10u, kFight = 7u };
/* The fight's step (sc2_bonus_fighters.c) */
constexpr uint32_t kFightStep = 0x00398968u;
enum : uint32_t { kRoundOver = 5u, kStageShown = 6u, kIntros = 7u, kInfernoAppears = 12u, kAfterInferno = 15u };

/* Someone may be speaking. A costume loaded then takes the place in memory of the line shown under the picture, which
   turned into stray letters: a suit chosen meanwhile is put on once the next round is called. */
bool Speaking()
{
    const uint32_t step = Get<uint32_t>(kFightStep);
    return step == kRoundOver || step == kStageShown || step == kIntros || step == kInfernoAppears || step == kAfterInferno;
}

enum : uint32_t { kLoadAgain = 1u, kLoaded = 5u }; /* (a fighter's +0x4cf0: where its loader, 0x4C8C0, is) */
enum : uint16_t { kUp = 1u, kDown = 2u, kLeft = 4u, kRight = 8u };
enum : unsigned { kAccept = 0x10u, kCancel = 0x20u, kMark = 0x40u, kOpen = 0x80u, kColours = 0x100u };

struct Chooser {
    bool open = false;
    uint32_t port = 0u;    /* (whose controls it takes) */
    size_t before = 0;     /* (worn as it opened: B puts it back on) */
    uint32_t character = 0u;
    size_t at = 0;         /* (the row; put on once the player rests on it: `rest` counts down to that) */
    unsigned rest = 0u;
    bool colours = false;  /* (Y: the worn suit's colours) */
    int part = 0;          /* (the top, the bottom, both) */
    float x = 0.0f, y = 0.0f, value = 90.0f;
    ClothColour kept[kClothParts]; /* (as they were: B puts them back) */
} choosers[2]; /* (by the fighter's side) */
struct PortState {
    unsigned held = 0u, frames = 0u, cross = 0u;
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
    if (down(Y)) now |= kColours;
    return now;
}

/* The side's fighter, if a fight is on and it has suits */
Fighter *FightFighter(int side)
{
    if (fighters.empty() || sc2_net_live || Get<uint32_t>(kScene) != kFight) return nullptr;
    return Of(SideCharacter(side));
}

/* The right stick in a fight goes through a fighter's suits, its list shown: a push is one on or back, held it runs, faster
   the longer. The suit is put on once the stick is let go; its click makes the one stopped at a favourite, or not one. */
constexpr unsigned kRestReads = 14u, kListReads = 360u;
/* Pressing the stick in tips it too: a step taken just before the click (kTipReads) was the thumb going down, and is
   taken back; from the click until a moment after it is let go (kSettleReads) the stick goes nowhere. */
constexpr unsigned kTipReads = 8u, kSettleReads = 12u;
struct Browser {
    size_t at = 0, before = 0;      /* (before: the suit it was on ahead of the last step from the middle) */
    unsigned stepped = kTipReads;   /* (reads since that step) */
    bool opened = false;            /* (that step brought the list up) */
    unsigned rest = 0u, shown = 0u; /* (reads until it is put on; until the list goes) */
    std::string note;
} browsers[2]; /* (by the fighter's side) */

void FightStick(uint32_t port, const RecompInputGamepad &pad)
{
    static unsigned held[2], frames[2];
    static int last_side[2];
    static bool click[2];
    static unsigned settle[2];
    int x = pad.thumb_rx, y = pad.thumb_ry;
    bool r3 = (pad.buttons & 0x80u) != 0u ||
        (port == 0u && (recomp_input_host_pad_buttons() >> SDL_GAMEPAD_BUTTON_RIGHT_STICK & 1u) != 0u);
    /* (tests: SC2_SUITS_STICK=N[,HOLD[,CLICK[,WAIT]]], a push right, then down, every N reads, HOLD reads long (10), then a
       click WAIT reads after it (40; below 0, before its end): CLICK 1 after each, 2 after every second pair) */
    static const char *const push = std::getenv("SC2_SUITS_STICK");
    static unsigned reads;
    if (push && port == 0u) {
        int each = 0, hold = 10, tap = 0, wait = 40; /* (the click that many reads after; below 0, still held) */
        std::sscanf(push, "%d,%d,%d,%d", &each, &hold, &tap, &wait);
        const unsigned every = static_cast<unsigned>(std::max(20, each)), turn = reads++;
        if (turn % every < static_cast<unsigned>(hold)) (turn / every % 2u ? y : x) = turn / every % 2u ? -32000 : 32000;
        r3 = (tap == 1 || (tap == 2 && turn / every % 4u > 1u)) && turn % every == static_cast<unsigned>(hold + wait);
    }
    const bool clicked = r3 && !click[port];
    click[port] = r3;
    settle[port] = r3 ? kSettleReads : settle[port] != 0u ? settle[port] - 1u : 0u;
    if (settle[port] != 0u) x = y = 0;
    unsigned now = 0u;
    if (std::abs(x) > 24000 && std::abs(x) > 2 * std::abs(y)) now = x > 0 ? kRight : kLeft;
    else if (std::abs(y) > 24000 && std::abs(y) > 2 * std::abs(x)) now = y > 0 ? kUp : kDown;
    frames[port] = now == held[port] ? frames[port] + 1u : 0u;
    held[port] = now;
    if (clicked) {
        const int side = last_side[port];
        const Fighter *fighter = FightFighter(side);
        Browser &one = browsers[side];
        if (fighter && one.stepped < kTipReads && one.before < fighter->suits.size()) {
            one.at = one.before;
            one.stepped = kTipReads;
            if (one.opened) one.shown = one.rest = 0u; /* (no list yet: the click was not for it) */
        }
        if (fighter && one.shown != 0u && one.at < fighter->suits.size()) {
            const size_t which = static_cast<size_t>(fighter - fighters.data());
            const bool add = !SuitFavourite(which, one.at);
            MarkSuit(which, one.at, add);
            one.note = add ? "* Now a favorite" : "No longer a favorite";
            one.shown = kListReads;
        }
    }
    if (now == 0u) return;
    const unsigned t = frames[port];
    /* (again after 22 reads, every 6; after a second and a half every 3; after three, every read) */
    if (t != 0u && (t < 22u || (t < 90u && t % 6u != 4u) || (t >= 90u && t < 180u && t % 3u != 0u))) {
        if (FightFighter(last_side[port])) browsers[last_side[port]].rest = kRestReads;
        return;
    }
    const int side = static_cast<int>(now & (kLeft | kRight) ? port : 1u - port);
    const Fighter *fighter = FightFighter(side);
    if (!fighter) return;
    last_side[port] = side;
    Browser &one = browsers[side];
    const size_t count = fighter->suits.size();
    if (t == 0u) one.opened = one.shown == 0u;
    if (one.shown == 0u || one.at >= count) one.at = fighter->worn;
    if (t == 0u) {
        one.before = one.at;
        one.stepped = 0u;
    }
    one.at = Next(*fighter, one.at, (now & (kRight | kDown)) != 0u);
    one.rest = kRestReads;
    one.shown = kListReads;
    one.note.clear();
}

/* A suit changed on the versus screen, with the stage about to be set up, left the stage far too bright from then on: one
   is put on only once the match is at its stage (the opening's step, 0x398942: 2 the versus screen, 1 the stage's
   introduction and the fight) and both fighters have been there for kSetUpReads. The list can be used before. A fighter
   the game loads itself is another match's; one loaded for a suit (`reloading`) is not. */
constexpr unsigned kSetUpReads = 90u;
bool FightSetUp()
{
    static unsigned reads;
    bool all = true;
    for (uint32_t side = 0u; side < 2u; ++side) {
        if (Get<uint32_t>(SC2_FIGHTER_RECORD + side * SC2_FIGHTER_STRIDE + SC2_FIGHTER_FIELD(0x4cf0u)) == kLoaded) continue;
        all = false;
        if (!reloading[side]) reads = 0u;
    }
    if (Get<uint32_t>(kScene) != kFight || Get<uint16_t>(0x00398942u) != 1u) reads = 0u;
    else if (all && reads < kSetUpReads && ++reads == kSetUpReads) std::fprintf(stderr, "recomp sc2: suits can change in this match\n");
    return reads >= kSetUpReads;
}

/* Once a read: what the players stopped at is put on, and a list no longer used goes */
void FightBrowse()
{
    const bool set_up = FightSetUp();
    for (int side = 0; side < 2; ++side) {
        Browser &one = browsers[side];
        const Fighter *fighter = FightFighter(side);
        if (!fighter || one.at >= fighter->suits.size()) {
            one = Browser{};
            continue;
        }
        if (one.stepped < kTipReads) ++one.stepped;
        if (one.rest != 0u) {
            if ((one.rest > 1u || set_up) && --one.rest == 0u && fighter->worn != one.at) {
                outfit_first[side] = true;
                WearSuit(static_cast<size_t>(fighter - fighters.data()), one.at);
            }
        } else if (one.shown != 0u) {
            --one.shown;
        }
    }
}

void Open(int side, uint32_t port)
{
    Fighter *fighter = SideFighter(side);
    if (!fighter) return;
    choosers[side] = Chooser{};
    choosers[side].open = true;
    choosers[side].port = port;
    choosers[side].before = choosers[side].at = fighter->worn;
    choosers[side].character = SideCharacter(side);
    outfit_first[side] = true;
    std::fprintf(stderr, "recomp sc2: suits open for player %d (%s)\n", side + 1, fighter->name.c_str());
}

/* The parts the worn suit has: 1 for a one-piece (or while it is still being put on) */
int Parts(const Fighter &fighter)
{
    const Place &place = fighter.places[0];
    return place.holds == static_cast<int>(fighter.worn) && place.facts.has[kTop] && !place.facts.has[kBottom] ? 1 : 2;
}

void WheelFrom(Chooser &one, const ClothColour &colour)
{
    const float angle = static_cast<float>(colour.hue) * 3.14159265f / 180.0f, out = static_cast<float>(colour.saturation) / 100.0f;
    one.x = out * std::cos(angle);
    one.y = out * std::sin(angle);
    one.value = static_cast<float>(colour.value);
}

void OpenColours(Chooser &one, Fighter &fighter)
{
    Suit &suit = fighter.suits[fighter.worn];
    one.colours = true;
    one.part = Parts(fighter) == 1 ? 0 : 2;
    std::copy(std::begin(suit.colour), std::end(suit.colour), one.kept);
    WheelFrom(one, suit.colour[0]);
}

/* The colours' page: the left stick moves the spot on the wheel, the triggers make it darker and lighter, the D-pad
   chooses the part (left, right) and the way (up, down), X is the suit's own colours */
void ColoursPad(Chooser &one, Fighter &fighter, const RecompInputGamepad &pad, unsigned pressed, unsigned cross)
{
    enum { LeftTrigger = 6, RightTrigger };
    Suit &suit = fighter.suits[fighter.worn];
    const ClothColour was[kClothParts] = {suit.colour[0], suit.colour[1]};
    const bool single = Parts(fighter) == 1;
    if (single) one.part = 0;
    const int from = one.part == 1 ? 1 : 0, to = one.part == 0 ? 0 : 1;
    const auto each = [&](auto &&change) { for (int part = from; part <= to; ++part) change(suit.colour[part]); };
    if (!single && (cross & (kLeft | kRight))) {
        one.part = (one.part + (cross & kRight ? 1 : 2)) % 3;
        WheelFrom(one, suit.colour[one.part == 1 ? 1 : 0]);
        return;
    }
    if (cross & (kUp | kDown)) {
        const int mode = (suit.colour[from].mode + (cross & kDown ? 1 : kClothModes - 1)) % kClothModes;
        each([&](ClothColour &colour) { colour.mode = mode; });
    }
    if (pressed & kMark) {
        each([](ClothColour &colour) { colour = ClothColour{}; });
        WheelFrom(one, suit.colour[from]);
    }
    const float sx = static_cast<float>(pad.thumb_lx) / 32768.0f, sy = static_cast<float>(pad.thumb_ly) / 32768.0f;
    const float push = std::sqrt(sx * sx + sy * sy);
    const float turn = static_cast<float>(pad.analog_buttons[RightTrigger]) - static_cast<float>(pad.analog_buttons[LeftTrigger]);
    const bool moved = push > .25f, lit = std::abs(turn) > 40.0f;
    if (moved) {
        one.x += .025f * sx * push;
        one.y += .025f * sy * push;
        const float out = std::sqrt(one.x * one.x + one.y * one.y);
        if (out > 1.0f) { one.x /= out; one.y /= out; }
    }
    if (lit) one.value = std::clamp(one.value + turn / 255.0f, 0.0f, 100.0f);
    if (moved || lit) {
        const int hue = (static_cast<int>(std::lround(std::atan2(one.y, one.x) * 180.0f / 3.14159265f)) + 360) % 360;
        const int out = std::min(100, static_cast<int>(std::lround(100.0f * std::sqrt(one.x * one.x + one.y * one.y))));
        const int mode = suit.colour[from].mode == kOwnColours ? kSolid : suit.colour[from].mode;
        each([&](ClothColour &colour) { colour = {mode, hue, out, static_cast<int>(std::lround(one.value))}; });
    }
    if (pressed & kCancel) std::copy(std::begin(one.kept), std::end(one.kept), suit.colour);
    if (!(suit.colour[0] == was[0] && suit.colour[1] == was[1]))
        for (Place &place : fighter.places)
            if (place.holds == static_cast<int>(fighter.worn)) ShowColours(fighter, place);
    if (pressed & (kAccept | kCancel | kColours)) {
        one.colours = false;
        if (!(suit.colour[0] == one.kept[0] && suit.colour[1] == one.kept[1])) KeepColours(fighter, suit);
    }
}

} // namespace

bool SuitsPad(uint32_t port, RecompInputGamepad *gamepad, bool sampled)
{
    if (port >= 2u || !sampled || fighters.empty()) return sampled;
    if (port == 0u) sc2_fit_pad((gamepad->buttons & 0xe0u) == 0xe0u);   /* (Back and both sticks pressed in) */
    if (Get<uint32_t>(kScene) == kFight && !sc2_free_camera_flying()) FightStick(port, *gamepad);
    if (port == 0u) FightBrowse();
    PortState &state = ports[port];
    const unsigned now = Buttons(*gamepad), pressed = now & ~state.held;
    state.frames = now == state.held ? state.frames + 1u : 0u;
    state.held = now;
    const unsigned cross = gamepad->buttons & 0xfu & ~state.cross;
    state.cross = gamepad->buttons & 0xfu;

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
    if (side >= 0 && choosers[side].rest != 0u && (now & 0xfu) == 0u && --choosers[side].rest == 0u)
        WearSuit(static_cast<size_t>(SideFighter(side) - fighters.data()), choosers[side].at);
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
    const size_t which = static_cast<size_t>(&fighter - fighters.data());
    state.swallow = true;
    const RecompInputGamepad pad = *gamepad;
    *gamepad = RecompInputGamepad{};
    if (choosers[side].colours) {
        ColoursPad(choosers[side], fighter, pad, pressed, cross);
        return sampled;
    }
    Chooser &one = choosers[side];
    const auto wear = [&] {
        one.rest = 0u;
        WearSuit(which, one.at);
    };
    if (pressed & kColours) {
        wear();
        OpenColours(one, fighter);
        return sampled;
    }
    if (pressed & (kAccept | kOpen)) {
        wear();
        one.open = false;
    }
    if (pressed & kCancel) {
        one.at = one.before;
        wear();
        one.open = false;
    }
    if (pressed & kMark) MarkSuit(which, one.at, !SuitFavourite(which, one.at));
    /* (held it runs; the one stopped at is put on) */
    const unsigned run = state.frames >= 150u ? 1u : state.frames >= 80u ? 2u : 5u;
    const unsigned rows = pressed | (state.frames >= 24u && (state.frames - 24u) % run == 0u ? now & 0xfu : 0u);
    if (rows & (kUp | kDown)) {
        one.at = Next(fighter, one.at, (rows & kDown) != 0u);
        one.rest = 10u;
    }
    if ((pressed & (kLeft | kRight))) wear();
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
    const auto suits = [&list](const Fighter &of, size_t chosen) {
        const std::vector<size_t> all = Listed(of, chosen);
        const int count = static_cast<int>(all.size()), at = static_cast<int>(std::find(all.begin(), all.end(), chosen) - all.begin());
        const int rows = std::min(count, static_cast<int>(SuitsList::kRows)), first = std::max(0, std::min(at - rows / 2, count - rows));
        list.rows = rows;
        list.at = at - first;
        list.title = of.name + (favourites_only && !of.favourites.empty() ? "  * " : "  ") + std::to_string(at + 1) + "/" + std::to_string(count);
        for (int i = 0; i < rows; ++i) {
            const size_t suit = all[static_cast<size_t>(first + i)];
            list.row[i] = of.suits[suit].name;
            list.favourite[i] = std::find(of.favourites.begin(), of.favourites.end(), suit) != of.favourites.end();
        }
    };
    if (const Fighter *fighting = FightFighter(player)) {
        const Browser &one = browsers[player];
        if (one.shown == 0u || one.at >= fighting->suits.size()) return false;
        suits(*fighting, one.at);
        list.edge = true;
        list.foot = one.note.empty() ? "Right stick: next  Click it: favorite" : one.note;
        return true;
    }
    if (!fighter) return false;
    const Chooser &one = choosers[player];
    const bool few = favourites_only && !fighter->favourites.empty();
    const size_t many = few ? fighter->favourites.size() : fighter->suits.size();
    hint = fighter->name + ": " + std::to_string(many) + (few ? " favorite" : " suit") + (many == 1u ? "" : "s");
    if (!one.open) return true;
    if (one.colours) {
        static const char *const kModes[] = {"Its own", "Solid", "Shift"};
        const Suit &suit = fighter->suits[fighter->worn];
        const ClothColour &colour = suit.colour[one.part == 1 ? 1 : 0];
        const char *const part = Parts(*fighter) == 1 ? "Whole suit" : one.part == 0 ? "Top" : one.part == 1 ? "Bottom" : "Both";
        float rgb[3];
        HueToRgb(static_cast<float>(colour.hue), static_cast<float>(colour.saturation) / 100.0f, static_cast<float>(colour.value) / 100.0f, rgb);
        list.wheel = true;
        list.x = one.x;
        list.y = one.y;
        list.light = one.value / 100.0f;
        list.color = 0xff000000u | static_cast<unsigned>(255.0f * rgb[2]) << 16 | static_cast<unsigned>(255.0f * rgb[1]) << 8 |
            static_cast<unsigned>(255.0f * rgb[0]);
        list.title = "Colors: " + suit.name;
        list.rows = 3;
        list.at = -1;
        list.row[0] = std::string("Part   < ") + part + " >";
        list.row[1] = std::string("Style  ^ ") + kModes[colour.mode] + " v";
        list.row[2] = "Light  " + std::to_string(colour.value) + "%  (LT, RT)";
        list.foot = "A keep   B put back   X its own";
        return true;
    }
    suits(*fighter, one.at);
    list.foot = "A keep  B put back  X favorite  Y colors";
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
        const std::vector<size_t> few = Buttoned(*fighter);
        if (asked - own >= few.size()) {
            *outfit = 0u;
            return 0u;
        }
        suit = few[asked - own];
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
    const Fighter *fighter = Known(character);
    if (!fighter || player >= 2u) return 0;
    if (!suits_on) {   /* (just switched off: the game's own on whoever is shown; an outfit past them is the first) */
        const bool changed = loaded_as[player] == character && loaded[player] != fighter->changes;
        outfit_first[player] = false;
        loaded_as[player] = character;
        loaded[player] = fighter->changes;
        if (*outfit >= static_cast<uint32_t>(fighter->own)) *outfit = 0u;
        return changed;
    }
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
    if (player >= 2u || fighters.empty() || sc2_net_live || Get<uint32_t>(kScene) != kFight ||
        !Known(SideCharacter(static_cast<int>(player))) || Get<uint32_t>(state) != kLoaded)
        return;
    if (reloading[player]) {
        reloading[player] = false;
        std::fprintf(stderr, "recomp sc2: player %u's suit is on\n", player + 1u);
    }
    if (Speaking()) return;
    /* (tests: SC2_SUITS_EVERY=N, the next suit every N frames) */
    static const char *const every = std::getenv("SC2_SUITS_EVERY");
    static uint32_t frames;
    if (every && player == 0u && suits_on && ++frames % static_cast<uint32_t>(std::max(1, std::atoi(every))) == 0u) {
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

/* A list is shown in the fight: the right stick's click is its (a favourite), not the free camera's */
extern "C" int sc2_suits_browsing(void)
{
    return sc2::Get<uint32_t>(sc2::kScene) == sc2::kFight && (sc2::browsers[0].shown != 0u || sc2::browsers[1].shown != 0u);
}
