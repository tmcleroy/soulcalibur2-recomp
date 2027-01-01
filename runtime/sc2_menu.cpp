/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The in-game menu, laid out and worked as every port's (recomp-common menu_layout.h and menu_sdl.h). Esc or F1,
   Android's Back, a gamepad's Guide, its left stick's click, its Back or Start and Back together open it after a
   Swap, and close it again from any page; Backspace and B go back a page. The game stays paused there (its next
   frame waits) and its sound with it, while the menu draws itself over a copy of the frame the window showed
   (recomp_d3d_presenter_read_frame) and the presenter shows that picture instead. A key or button the player gave
   the game does only that. */
#include "sc2_menu.h"
#include "d3d_texture_replace.h"
#include "sc2_touch.h"

#include "sc2_settings.h"
#include "sc2_crt.h"
#include "sc2_online.h"
#include "sc2_pictures.h"
#include "sc2_state.h"
#include "sc2_suits.h"
#include "sc2_version.h"
#include "sc2_training.h"
#include "../recomp-common/menu.h"
#include "../recomp-common/menu_layout.h"
#include "../recomp-common/menu_look.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/menu_theme_file.h"
#include "../recomp-common/shader_params.h"
#include "../recomp-common/crt_picture.h"
#include "../recomp-common/idle_cursor.h"
#include "../recomp-common/icon.h"
#include "../recomp-common/state_slots.h"
#include "../assets/icon/icon_png.h"

#include "audio_output.h"
#include "d3d8_adapter.h"
#include "d3d_shader_preset.h"
#include "d3d_vblank.h"
#include "input_host_win32.h"
#include "input_keyboard_win32.h"
extern "C" {
#include "scene_freeze_adapter.h"
#include "program_manual.h"
#include "sc2_hooks.h"
#include "sc2_mesh.h"
#include "sc2_voices.h"
#include "stop_report.h"
#include "runtime.h"
}
#include "xbox_memory_layout.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include "../recomp-common/hotkey.h"
#include <atomic>
#include <filesystem>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

extern "C" void recomp_screenshot_request(void);

namespace sc2 {

namespace {

recomp::Menu menu;
recomp::Bindings bindings;
std::string settings_path;
/* The Shader feature's choice (SetShader) */
int shader_choice;
/* The Shader settings page: the drawing preset's own settings (recomp-common/shader_params.h; the runtime's list, d3d_shader_preset.h),
   their values (the player's kept ones, else the preset's) and the key they are kept by in settings.ini (the Shader choice
   they were made for: the page's rows are of the preset that draws now, which a Shader changed in the open menu
   draws only once the game runs again, so such rows are left alone until the menu is opened again) */
std::vector<recomp::shaders::Parameter> shader_parameters;
std::vector<float> shader_values;
std::vector<recomp::shaders::Row> shader_rows;
std::string shader_asked_key, shader_listed_key;
unsigned shader_generation;

/* The runtime's parameters again when its preset has changed (each present, and as the menu opens), with the kept
   values set in it. The list is the chain's, which the presenter made at a present: its values go to the next. */
void ReadShaderParameters()
{
    unsigned count = 0;
    if (recomp_d3d_shader_parameters(nullptr, 0, &count) == shader_generation) return;
    std::vector<RecompD3dShaderParameter> list(count);
    unsigned now = 0;
    shader_generation = recomp_d3d_shader_parameters(list.data(), count, &now);
    list.resize(std::min(count, now));
    shader_parameters.clear();
    for (const RecompD3dShaderParameter &one : list)
        shader_parameters.push_back({one.name, one.description, one.value, one.minimum, one.maximum, one.step});
    shader_listed_key = shader_asked_key;
    recomp::Ini ini(settings_path);
    if (!settings_path.empty()) ini.load();
    shader_values = recomp::shaders::Values(ini, shader_listed_key, shader_parameters);
    for (size_t i = 0; i < shader_parameters.size(); ++i)
        if (shader_values[i] != shader_parameters[i].initial)
            recomp_d3d_set_shader_parameter(shader_parameters[i].name.c_str(), shader_values[i]);
}

/* The features the menu offers (those that work while playing): their places in Features() */
std::vector<size_t> menu_features;

/* The features the menu changes while playing: training's, and what an online match shows (sc2_online.h). -1: not
   one of them. */
int chest_choice()
{
    for (int i = 1; i < 6; ++i)
        if (ChestMotion(i) == sc2_chest_motion) return i;
    return 0;
}

int skin_choice()
{
    for (int i = 1; i < 4; ++i) {
        float amounts[2];
        SkinShading(i, amounts);
        if (amounts[0] == recomp_d3d_skin[0] && amounts[1] == recomp_d3d_skin[1]) return i;
    }
    return 0;
}

int contact_choice()
{
    for (int i = 1; i < 4; ++i)
        if (ContactShadows(i) == recomp_d3d_occlusion) return i;
    return 0;
}

int chest_size_choice()
{
    for (int i = 1; i < kChestSizes; ++i)
        if (ChestSize(i) == sc2_chest_size) return i;
    return 0;
}

int FeatureValue(const std::string &name)
{
    Training &training = TrainingState();
    OnlineShown &online = OnlineDisplay();
    if (name == "health_refill") return training.health_refill;
    if (name == "infinite_time") return training.infinite_time;
    if (name == "input_display") return training.input_display;
    if (name == "combo_readout") return training.combo_readout;
    if (name == "hit_boxes") return training.hit_boxes;
    if (name == "frame_data") return training.frame_data;
    if (name == "endless") return training.endless;
    if (name == "no_damage_p1") return training.no_damage[0];
    if (name == "no_damage_p2") return training.no_damage[1];
    if (name == "one_hit") return training.one_hit;
    if (name == "fps_counter") return training.fps_counter;
    if (name == "frame_time_graph") return training.frame_time_graph;
    if (name == "full_height") return sc2_full_height;
    if (name == "chest_motion") return chest_choice();
    if (name == "chest_size") return chest_size_choice();
    if (name == "skin_shading") return skin_choice();
    if (name == "contact_shadows") return contact_choice();
    if (name == "smooth_fighters") return sc2_mesh_smooth;
    if (name == "mono_sound") return recomp_audio_output_mono();
    if (const int character = VoiceCharacter(name); character >= 0) return sc2_voice_choice[character];
    if (name == "hd_textures") return TexturesHd();
    if (name == "texture_dump") return TexturesDump();
    if (name == "shader") return shader_choice;
    if (name == "dummy") return static_cast<int>(training.dummy);
    if (name == "online_ping") return online.ping;
    if (name == "online_delay") return online.delay;
    if (name == "online_hide_names") return online.hide_names;
    return -1;
}

void SetFeatureValue(const std::string &name, int value)
{
    Training &training = TrainingState();
    OnlineShown &online = OnlineDisplay();
    if (name == "health_refill") training.health_refill = value != 0;
    else if (name == "infinite_time") training.infinite_time = value != 0;
    else if (name == "input_display") training.input_display = value != 0;
    else if (name == "combo_readout") training.combo_readout = value != 0;
    else if (name == "hit_boxes") training.hit_boxes = value != 0;
    else if (name == "frame_data") training.frame_data = value != 0;
    else if (name == "endless") training.endless = value != 0;
    else if (name == "no_damage_p1") training.no_damage[0] = value != 0;
    else if (name == "no_damage_p2") training.no_damage[1] = value != 0;
    else if (name == "one_hit") training.one_hit = value != 0;
    else if (name == "fps_counter") training.fps_counter = value != 0;
    else if (name == "frame_time_graph") training.frame_time_graph = value != 0;
    else if (name == "full_height") sc2_full_height = value != 0;
    else if (name == "chest_motion") sc2_chest_motion = ChestMotion(value);
    else if (name == "chest_size") sc2_chest_size = ChestSize(value);
    else if (name == "skin_shading") SkinShading(value, recomp_d3d_skin);
    else if (name == "contact_shadows") recomp_d3d_occlusion = ContactShadows(value);
    else if (name == "smooth_fighters") sc2_mesh_smooth = value;
    else if (const int character = VoiceCharacter(name); character >= 0) sc2_voice_choice[character] = value;
    else if (name == "mono_sound") recomp_audio_output_set_mono(value != 0);
    else if (name == "hd_textures") ApplyTextures(settings_path, value != 0, TexturesDump());
    else if (name == "texture_dump") ApplyTextures(settings_path, TexturesHd(), value != 0);
    else if (name == "shader") SetShader(value);
    else if (name == "dummy") training.dummy = static_cast<Dummy>(value);
    else if (name == "online_ping") online.ping = value != 0;
    else if (name == "online_delay") online.delay = value != 0;
    else if (name == "online_hide_names") online.hide_names = value != 0;
}

/* The speeds the menu offers (- and = too), slowest first, as every port's (layout::kSpeeds): the game's frames to
   the display's */
constexpr int kFullSpeed = recomp::layout::kFull;
constexpr int kSpeedCount = recomp::layout::kSpeedCount;
int speed = kFullSpeed;

/* The menu's commands, by their place in MenuConfig::commands (the CRT picture's not on Android: no CRT there) */
#ifdef __ANDROID__
enum Command { kHost, kStartOver, kUnlock, kUnlockWeaponMaster, kExportPictures, kShowPictures, kJoinCode, kJoinListed, kCrtPicture = -1 };
#else
enum Command { kHost, kStartOver, kUnlock, kUnlockWeaponMaster, kExportPictures, kShowPictures, kCrtPicture, kJoinCode, kJoinListed };
#endif

/* Joining from the Online page: the lobby's matches shown (by their place after kJoinListed), and the code being
   typed for "Join with a code" (shown in the menu's note) */
std::vector<OpenMatch> listed;
constexpr const char *kCostume = "Costume";
int suits_on_command = -1, suits_only_command = -1, suits_colours_command = -1, suits_favourites_command = -1, suits_sure = -1; /* (suits_sure: chosen once) */
int suits_command = -1; /* (the wardrobe's, by its place in the commands: only with suits, sc2_suits.h) */
bool typing_code;
std::string typed_code;

bool escape_free = true, back_free = true;

/* --export-pictures (ExportPicturesAt) */
uint32_t export_present;
std::string export_folder;

struct Shot {
    uint32_t present = 0;
    std::string keys, path;
} shot;

/* Hotkeys (recomp-common/hotkey.h): a key or gamepad button given to a menu option, which steps it while playing. Kept
   in settings.ini's [menu] hotkeys. The key and button presses come from an event watch (WatchEvents), queued, and are
   handled on the game's thread: in OnPresent while the menu is closed, in the menu's loop while it asks for one. */
recomp::Hotkeys hotkeys;
std::vector<std::string> hotkey_ids;   /* (each menu feature's id, as menu_features lists them) */
bool hotkeys_loaded = false;
std::mutex hotkey_lock;
std::vector<SDL_Event> hotkey_events;

/* Menu-option hotkeys are off for now, as cps2recomp's (its kHotkeys): the code stays, the rows show no hotkey and H or Y
   gives none. Joining a match from the menu's Online tab is off too: the tab holds Host a match alone, and the launcher's
   Online page joins (cps2recomp's menu has the same). */
constexpr bool kHotkeys = false;
constexpr bool kJoinInMenu = false;

/* What the in-game menu leaves to the launcher, to keep it to what a player changes while playing (as cps2recomp's
   InGameMenu): the set-once settings (the textures' dump; the online match's display options, which the launcher's
   Online page has). HD textures is in both, to see the pack against the game's own while playing */
bool InGameMenu(const std::string &name)
{
    for (const char *one : {"texture_dump", "online_ping", "online_delay", "online_hide_names",
                            "display_borderless"})
        if (name == one) return false;
    return true;
}

/* The order a page's rows come in, those most often changed first (as cps2recomp's MenuRank) */
int MenuRank(const std::string &name)
{
    static const char *const order[] = {
        "shader", "hd_textures", "full_height", "skin_shading", "contact_shadows", "smooth_fighters", "chest_size", "chest_motion", "fps_counter",                                /* Display */
        "shader", "hd_textures", "full_height", "fps_counter", "frame_time_graph",                                /* Display */
        "health_refill", "infinite_time", "input_display", "hit_boxes", "frame_data", "combo_readout", "dummy", /* Training */
        "endless",                                                                           /* Modes */
    };
    for (size_t i = 0; i < sizeof order / sizeof *order; ++i)
        if (name == order[i]) return static_cast<int>(i);
    return static_cast<int>(sizeof order / sizeof *order);
}

/* The page a feature is on in the menu: the standard pages' names for this port's categories (the launcher keeps
   its own headings: Graphics, Training, Modes) */
std::string MenuCategory(const std::string &category)
{
    if (category == "Graphics") return recomp::layout::kDisplay;
    if (category == "Training") return recomp::layout::kTraining;
    if (category == "Modes") return recomp::layout::kModes; /* (Endless battle, beside Training mode) */
    return category;
}

/* What each save-state slot holds, for the menu (MenuConfig::slotInfo). The states are kept in memory while the game
   runs (sc2_frame.cpp), so this is too: when it was saved and a picture of the screen then, taken from the
   presenter's frame readback. No "where": nothing here says the stage or the fighters. */
recomp::MenuSlotInfo slot_info[kStateSlots + 1];

void NoteSlot(int slot, const std::vector<uint32_t> &frame, uint32_t width, uint32_t height)
{
    if (slot < 1 || slot > kStateSlots) return;
    recomp::MenuSlotInfo &info = slot_info[slot];
    info = recomp::MenuSlotInfo();
    info.used = true;
    info.when = recomp::slots::WhenWords(std::time(nullptr));
    if (width == 0u || height == 0u || frame.size() < static_cast<size_t>(width) * height) return;
    /* (a reminder, not a screenshot: the shape inside 192 x 192, each pixel the average of those it covers; the
       frame's pixels are 0xAARRGGBB, the menu's 0xAABBGGRR) */
    const uint32_t box = recomp::slots::kThumbWidth;
    const uint32_t tw = width >= height ? std::min(box, width) : std::max(1u, std::min(box, height) * width / height);
    const uint32_t th = width >= height ? std::max(1u, tw * height / width) : std::min(box, height);
    info.picture.width = static_cast<int>(tw);
    info.picture.height = static_cast<int>(th);
    info.picture.pixels.resize(static_cast<size_t>(tw) * th);
    for (uint32_t ty = 0; ty < th; ++ty) {
        const uint32_t y0 = ty * height / th, y1 = std::max(y0 + 1, (ty + 1) * height / th);
        for (uint32_t tx = 0; tx < tw; ++tx) {
            const uint32_t x0 = tx * width / tw, x1 = std::max(x0 + 1, (tx + 1) * width / tw);
            uint32_t r = 0, g = 0, b = 0, count = 0;
            for (uint32_t y = y0; y < y1; ++y)
                for (uint32_t x = x0; x < x1; ++x, ++count) {
                    const uint32_t c = frame[static_cast<size_t>(y) * width + x];
                    r += c >> 16 & 0xFFu;
                    g += c >> 8 & 0xFFu;
                    b += c & 0xFFu;
                }
            info.picture.pixels[static_cast<size_t>(ty) * tw + tx] = 0xFF000000u | r / count | (g / count) << 8 | (b / count) << 16;
        }
    }
}

/* A state saved in the slot (asked for here, done at the next frame; not in an online match): its words and picture
   kept for the menu, which asks again */
void SaveInSlot(int slot, const std::vector<uint32_t> &frame, uint32_t width, uint32_t height)
{
    if (sc2_net_live) return;
    AskSaveState(slot);
    NoteSlot(slot, frame, width, height);
    menu.ForgetSlots();
}

void Configure()
{
    namespace layout = recomp::layout;
    recomp::MenuConfig config;
    const auto &features = Features();
    menu_features.clear();
    for (size_t i = 0; i < features.size(); ++i) {
        if (FeatureValue(features[i].name) < 0 || !InGameMenu(features[i].name)) continue;
        menu_features.push_back(i);
    }
    std::stable_sort(menu_features.begin(), menu_features.end(),
        [&features](size_t a, size_t b) { return MenuRank(features[a].name) < MenuRank(features[b].name); });
    for (size_t i : menu_features) {
        config.features.push_back({MenuCategory(features[i].category), features[i].title, features[i].description,
            features[i].choices});
        if (features[i].name == "chest_size")   /* (in order, smallest to largest) */
            for (int place = 0; place < kChestSizes; ++place)
                config.features.back().choices[static_cast<size_t>(place)] = features[i].choices[static_cast<size_t>(ChestSizeAt(place))];
    }
    /* The Shader settings page's rows, after the features' (feature numbers from menu_features.size() on) */
    ReadShaderParameters();
    shader_rows = recomp::shaders::RowsOf(shader_parameters);
    shader_rows.resize(std::min(shader_rows.size(), shader_values.size()));
    for (const recomp::shaders::Row &row : shader_rows)
        config.features.push_back({recomp::shaders::kParametersPage, row.title, row.description, row.steps.labels});
    config.pages.push_back({recomp::shaders::kParametersPage, layout::kDisplay,
        recomp::shaders::kParametersPageDescription, false});
    config.pages.push_back({"Voices", layout::kSound, "Japanese or English for each fighter."});
    config.value = [](size_t feature) {
        if (feature >= menu_features.size()) {
            const size_t k = feature - menu_features.size();
            return k < shader_rows.size() && k < shader_values.size() ? shader_rows[k].steps.IndexOf(shader_values[k]) : 0;
        }
        const std::string &name = Features()[menu_features[feature]].name;
        return name == "chest_size" ? ChestSizePlace(FeatureValue(name)) : FeatureValue(name);
    };
    config.setValue = [](size_t feature, int value) {
        if (feature >= menu_features.size()) {
            /* (a Shader settings row: in the picture from the next frame, and kept for its preset) */
            const size_t k = feature - menu_features.size();
            if (k >= shader_rows.size() || k >= shader_values.size() || k >= shader_parameters.size() || shader_listed_key.empty() ||
                shader_listed_key != shader_asked_key)
                return;
            shader_values[k] = shader_rows[k].steps.ValueAt(value);
            recomp_d3d_set_shader_parameter(shader_parameters[k].name.c_str(), shader_values[k]);
            if (!settings_path.empty()) {
                recomp::Ini ini(settings_path);
                ini.load();
                recomp::shaders::Keep(ini, shader_listed_key, shader_parameters[k], shader_values[k]);
                ini.save();
            }
            return;
        }
        const size_t index = menu_features[feature];
        if (Features()[index].name == "chest_size") value = ChestSizeAt(value);
        SetFeatureValue(Features()[index].name, value);
        /* Kept for the next start, as the launcher keeps it (not the dummy: this run's) */
        if (!settings_path.empty() && !(Features()[index].flags & recomp::kFeatureSession)) {
            recomp::Ini ini(settings_path);
            ini.load();
            recomp::SetFeature(ini, Features(), index, value);
            ini.save();
        }
    };
    /* Online's page: hosting a match from here (cps2recomp's menu has it), or stopping */
    if (OnlineHosting())
        config.commands.push_back({layout::kOnline, "Stop hosting",
            "Others can no longer join: the match's code stops working. Your game goes on as it is."});
    else
        config.commands.push_back({layout::kOnline, "Host a match",
            "Others can join you online while you play on as you like: the match's code is on the screen to give "
            "them, and with your name from the launcher's Online page it's in the lobby too. When someone joins, "
            "the game starts over for the match. This row again stops hosting."});
    listed.clear();
    config.commands.push_back({layout::kTraining, "Start over",
        "The round again as its fighting began (Backspace while playing). Kept once a round's clock starts moving, "
        "or in Practice as its fighting begins."});
    config.commands.push_back({layout::kCheats, "Unlock everything",
        "Every character, stage, mode, weapon and Museum page the game unlocks, had now. The game keeps them in your "
        "save the next time it saves."});
    config.commands.push_back({layout::kCheats, "Unlock Weapon Master",
        "Every chapter and stage of Weapon Master, with the stages' second missions, and nothing else: characters, "
        "weapons and the Museum stay as they are. Done when the map opens, so choose it before going in or on "
        "the map itself, which opens again. Kept when you choose Save Data there."});
    const std::string pictures = PicturesFolder(settings_path);
    config.commands.push_back({"Pictures", "Export pictures",
        "Writes the Art Gallery's pictures (Hi-Res, Illustrations and Special, the guests' with them) as JPEG files to " +
            pictures + " (the pictures folder in your files: the launcher's YOUR FILES). Files already there are "
            "written over."});
    config.commands.push_back({"Pictures", "Show pictures folder",
        "Opens " + pictures + " (where Export pictures writes) in your file manager."});
#ifndef __ANDROID__
    /* (the Arcade monitor page: its two settings are the launcher's, so a mode the monitor can't take is never chosen
       while playing; here only the CRT picture, where Switchres made the mode: RunCrtPicture) */
    config.commands.push_back({"Arcade monitor", "CRT picture",
        "The picture's size and place on the CRT, set on the CRT itself: a test grid in place of the game, the d-pad "
        "or the arrows moving it, the shoulders or Q and E making it narrower or wider (the mode's own timings, never "
        "scaled). Kept for every game on this computer. Only with the CRT output on, on Windows or Linux (X11)."});
    config.pages.push_back({"Arcade monitor", layout::kDisplay,
        "A TV or arcade monitor of 15 kHz at the Xbox's own 640 x 480, interlaced: set on the launcher."});
#endif
    if (kJoinInMenu && OnlineCanHost()) {
        config.commands.push_back({layout::kOnline, "Join with a code",
            "Type the code the host's game shows (or the host's address) and press Return: the game starts again and "
            "joins their match."});
        std::vector<OpenMatch> now;
        const bool came = OnlineLobby(now);
        listed = now;
        if (!came) config.commands.push_back({layout::kOnline, "Open matches: looking...", "The lobby's open matches show here."});
        else if (now.empty())
            config.commands.push_back({layout::kOnline, "Open matches: none right now",
                "Matches players host in the lobby show here (the list is asked for again each time the menu opens)."});
        for (const OpenMatch &one : now) {
            const bool same = one.version == SC2_VERSION;
            config.commands.push_back({layout::kOnline, (same ? "Join " : "(") + (one.name.empty() ? one.code : one.name) +
                    (same ? "" : ": version " + one.version + ")"),
                same ? "Their match in the lobby (code " + one.code + "): the game starts again and joins it."
                     : "Their game is version " + one.version + " and yours " SC2_VERSION ": both need the same to play."});
        }
    }
    suits_command = -1;
    if (HaveSuits()) {
        suits_command = static_cast<int>(config.commands.size());
        config.commands.push_back({kCostume, "Swimsuits",
            "Every suit there is, as pictures: the one to wear, put on at once in a fight too, and favorites to go through "
            "with the outfit button on character select. In a fight the right stick goes through them: left and right "
            "your fighter's, up and down the other's; held it runs, and its click makes a suit a favorite."});
        suits_on_command = static_cast<int>(config.commands.size());
        config.commands.push_back({kCostume, SuitsOn() ? "Turn swimsuits off" : "Turn swimsuits on",
            SuitsOn() ? "Every fighter back in the game's own outfits, and the right stick and RB as they were. Your suits, favorites "
                        "and colors are kept for when it is on again."
                      : "The fighters in the suits you last chose, with your favorites and colors."});
        suits_only_command = static_cast<int>(config.commands.size());
        config.commands.push_back({kCostume, SuitFavouritesOnly() ? "Favorites only: on" : "Favorites only: off",
            "On: RB on character select and the right stick in a fight go through a fighter's favorites alone. A fighter "
            "with no favorites still has every suit. Swimsuits, above, always shows them all."});
        suits_colours_command = static_cast<int>(config.commands.size());
        config.commands.push_back({kCostume, "Reset every custom color",
            "Every suit of every fighter in its own colors again. Asks once more first."});
        suits_favourites_command = static_cast<int>(config.commands.size());
        config.commands.push_back({kCostume, "Clear every favorite",
            "No fighter has a favorite any more. To see them, or take away one: Swimsuits, then Y. Asks once more first."});
    }
    layout::Speeds(config);
    /* (layout::kSpeedDescription's words, with the Xbox for the board) */
    config.speedDescription = "Left/Right: slow motion, or faster than the Xbox. While playing, P stops the game and "
                              "starts it again; O goes on by one frame; - and = change the speed.";
    config.muted = [] { return recomp_audio_output_muted() != 0; };
    config.setMuted = [](bool muted) { recomp_audio_output_set_muted(muted ? 1 : 0); };
    /* (each option's hotkey, shown on its row: H or Y there gives it one) */
    hotkey_ids.clear();
    for (size_t index : menu_features) hotkey_ids.push_back(features[index].name);
    if (kHotkeys) {
        config.hotkey = [](size_t feature) { return feature < hotkey_ids.size() ? hotkeys.Of(hotkey_ids[feature]).Name() : std::string(); };
        config.hotkeyName = recomp::sdl::kHotkeyName;
    }
    /* (the icon at the command row's left: assets/icon) */
    static const recomp::MenuIcon icon = recomp::sdl::MenuIconOf(kIconPng, kIconPngSize);
    config.icon = icon;
    config.confirmName = recomp::sdl::kConfirmName;
    config.closeName = recomp::sdl::kCloseName;
    config.slotInfo = [](int slot) {
        return slot >= 1 && slot <= kStateSlots ? slot_info[slot] : recomp::MenuSlotInfo();
    };
    layout::Rows rows;
    rows.resetDescription = "Starts the game again, as if switched off and on: the window closes and opens again, "
                            "and the game reads your save as it last saved it.";
    layout::Tabbed(config, rows);
    if (suits_command >= 0) {
        /* (a tab of its own, after Display) */
        recomp::MenuTab costume;
        costume.name = kCostume;
        costume.pages.push_back(kCostume);
        config.tabs.insert(config.tabs.begin() + 2, costume);
    }
    /* (the Capture tab's: pictures taken out of the game) */
    config.pages.push_back({"Pictures", "",
        "Export the Art Gallery's pictures as JPEG files, and show the folder they go to.", false});
    for (recomp::MenuTab &tab : config.tabs) {
        if (tab.name == layout::kTabCapture) tab.pages.push_back("Pictures");
        /* (Tabbed, not knowing the page, made a row of it on the Game tab) */
        if (tab.name == layout::kTabGame)
            tab.rows.erase(std::remove_if(tab.rows.begin(), tab.rows.end(),
                [](const recomp::MenuRow &row) { return row.kind == recomp::MenuRow::Page && (row.title == "Pictures" || row.title == kCostume); }),
                tab.rows.end());
    }
    /* (an option's default, which X puts back and against which a row shows as changed: as the launcher's Enhanced
       preset has it, as Reset all options puts it) */
    {
        recomp::Ini preset("");
        recomp::SetPreset(preset, features, "enhanced");
        std::vector<int> defaults = recomp::FeatureValues(preset, features);
        config.defaultValue = [defaults = std::move(defaults)](size_t feature) {
            if (feature >= menu_features.size()) {
                const size_t k = feature - menu_features.size();
                return k < shader_rows.size() ? shader_rows[k].steps.initial : 0; /* (the preset's own value) */
            }
            const size_t index = menu_features[feature];
            const int initial = index < defaults.size() ? defaults[index] : 0;
            return Features()[index].name == "chest_size" ? ChestSizePlace(initial) : initial;
        };
    }
    config.tabsName = recomp::sdl::kTabsName;
    config.backName = recomp::sdl::kBackName;
    menu.Configure(std::move(config));
}

/* Reset all options: every feature as the launcher's default preset (Enhanced) has it, in settings.ini and, for
   those the menu changes while playing, now (cps2recomp's ResetFeatures). The menu puts the speed back to full. */
void ResetOptions()
{
    const auto &features = Features();
    recomp::Ini ini(settings_path);
    if (!settings_path.empty()) ini.load();
    recomp::SetPreset(ini, features, "enhanced");
    const std::vector<int> values = recomp::FeatureValues(ini, features);
    for (size_t i = 0; i < features.size() && i < values.size(); ++i) {
        const int now = FeatureValue(features[i].name);
        if (now >= 0 && now != values[i]) SetFeatureValue(features[i].name, values[i]);
    }
    if (!settings_path.empty()) ini.save();
}

/* The keys while the menu is open. A key's press is kept until the keys are next sampled (so that a quick tap between
   two of the game's frames is not lost), and recomp_input_scancode_held counts that kept press as held. In play the
   game samples them every frame; with the menu open nothing did, so a key was held for good after its first press
   and worked once: Down went one row and no further until the window lost the keyboard and got it back (issue #77:
   seen on Linux, the same everywhere; a gamepad was never affected). The menu samples them itself, once each time
   round its loop. */
uint8_t menu_keys[RECOMP_INPUT_SCANCODE_COUNT];
bool menu_sampling;

void SampleMenuKeys()
{
    menu_sampling = true;
    recomp_input_scancode_sample(menu_keys);
}

bool KeyHeld(uint32_t code)
{
    if (!menu_sampling) return recomp_input_scancode_held(code);
    return code < RECOMP_INPUT_SCANCODE_COUNT && menu_keys[code] != 0u;
}

/* The menu's buttons held now (menu_sdl.h's MenuHeld, from the keys the menu samples and the runtime's gamepads): the
   arrows, Return (not with Alt: full screen), Space or keypad Enter, Backspace, Q and E for the tabs; a gamepad's d-pad
   or left stick, South, East, and its shoulder buttons for the tabs unless the player has them off. */
unsigned Held(uint64_t pad)
{
    const auto key = [](SDL_Scancode code) { return KeyHeld(code); };
    const auto button = [&](SDL_GamepadButton b) { return (pad >> b & 1u) != 0u; };
    unsigned held = 0;
    if (key(SDL_SCANCODE_UP) || button(SDL_GAMEPAD_BUTTON_DPAD_UP)) held |= recomp::kMenuUp;
    if (key(SDL_SCANCODE_DOWN) || button(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) held |= recomp::kMenuDown;
    if (key(SDL_SCANCODE_LEFT) || button(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) held |= recomp::kMenuLeft;
    if (key(SDL_SCANCODE_RIGHT) || button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) held |= recomp::kMenuRight;
    if ((key(SDL_SCANCODE_RETURN) && !(SDL_GetModState() & SDL_KMOD_ALT)) || key(SDL_SCANCODE_SPACE) ||
        key(SDL_SCANCODE_KP_ENTER) || button(SDL_GAMEPAD_BUTTON_SOUTH))
        held |= recomp::kMenuConfirm;
    if (key(SDL_SCANCODE_BACKSPACE) || button(SDL_GAMEPAD_BUTTON_EAST)) held |= recomp::kMenuBack;
    static const bool shoulders = recomp::MenuTabButtonsFromEnvironment();
    if (key(SDL_SCANCODE_Q) || (shoulders && button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER))) held |= recomp::kMenuTabPrev;
    if (key(SDL_SCANCODE_E) || (shoulders && button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))) held |= recomp::kMenuTabNext;
    if (kHotkeys && (key(SDL_SCANCODE_H) || button(SDL_GAMEPAD_BUTTON_NORTH))) held |= recomp::kMenuHotkey;
    return held;
}

/* What closes the menu at once from any page (each as a bit, for its press): Esc, F1, Android's Back (menu_sdl.h's
   MenuKey; Tab is the game's here), a gamepad's Guide or left stick's click (MenuButton), its Back (which opens it
   when no player has it), and Start and Back together (MenuChord). */
enum : unsigned { kCloseEsc = 1, kCloseF1 = 2, kCloseAcBack = 4, kCloseGuide = 8, kCloseStick = 16, kCloseBack = 32,
    kCloseChord = 64 };
unsigned CloseHeld(uint64_t pad)
{
    const auto button = [&](SDL_GamepadButton b) { return (pad >> b & 1u) != 0u; };
    unsigned held = 0;
    held |= KeyHeld(SDL_SCANCODE_ESCAPE) ? kCloseEsc : 0u;
    held |= KeyHeld(SDL_SCANCODE_F1) ? kCloseF1 : 0u;
    held |= KeyHeld(SDL_SCANCODE_AC_BACK) ? kCloseAcBack : 0u;
    held |= button(SDL_GAMEPAD_BUTTON_GUIDE) && recomp::sdl::MenuButton(SDL_GAMEPAD_BUTTON_GUIDE) ? kCloseGuide : 0u;
    held |= button(SDL_GAMEPAD_BUTTON_LEFT_STICK) && recomp::sdl::MenuButton(SDL_GAMEPAD_BUTTON_LEFT_STICK) ? kCloseStick : 0u;
    held |= back_free && button(SDL_GAMEPAD_BUTTON_BACK) ? kCloseBack : 0u;
    held |= button(SDL_GAMEPAD_BUTTON_START) && button(SDL_GAMEPAD_BUTTON_BACK) ? kCloseChord : 0u;
    return held;
}

/* What opens it: F1, Android's Back, a gamepad's Guide or left stick's click where the player's choice has them do so
   (the launcher's Controllers page, MenuButton), Start and Back together; Esc and a gamepad's Back alone while no
   player has been given them, Back only where Guide opens it too (with Start and Back only, neither does alone). */
bool OpenHeld()
{
    if (OnlineInMatch()) return false; /* (the match would wait for the menu: Esc asks to leave, runner.cpp) */
    const uint64_t pad = recomp_input_host_pad_buttons();
    const auto button = [&](SDL_GamepadButton b) { return (pad >> b & 1u) != 0u; };
    const auto alone = [&](SDL_GamepadButton b) { return button(b) && recomp::sdl::MenuButton(b); };
    return recomp_input_scancode_held(SDL_SCANCODE_F1) || recomp_input_scancode_held(SDL_SCANCODE_AC_BACK) ||
        (escape_free && recomp_input_scancode_held(SDL_SCANCODE_ESCAPE)) || alone(SDL_GAMEPAD_BUTTON_GUIDE) ||
        alone(SDL_GAMEPAD_BUTTON_LEFT_STICK) ||
        (back_free && recomp::sdl::MenuButton(SDL_GAMEPAD_BUTTON_GUIDE) && button(SDL_GAMEPAD_BUTTON_BACK)) ||
        (button(SDL_GAMEPAD_BUTTON_START) && button(SDL_GAMEPAD_BUTTON_BACK));
}

/* The mouse in the menu. The presenter takes the window's events from SDL's queue itself (doa2u-re's pumpEvents),
   so the mouse's are copied here as they come (an event watch, called as SDL queues them, on the thread that pumps)
   while the menu is open, and handed to the menu each time round its loop. */
std::mutex mouse_lock;
std::vector<SDL_Event> mouse_events;
std::vector<std::string> dropped_files; /* (their names, which are only SDL's until the event is done with) */
std::atomic<bool> mouse_wanted{false};

/* The mouse pointer hidden while it is still (recomp-common's idle_cursor.h). Every SDL event passes the watch below on
   the presenter's pump, the same thread as OnPresent's frames and the menu's loops, which say each frame whether
   something that takes the mouse (the menu, the CRT picture) is open. */
recomp::sdl::IdleMouse idle_mouse;

bool SDLCALL MouseWatch(void *, SDL_Event *event)
{
    idle_mouse.Event(*event);
    if ((event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) || event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        event->type == SDL_EVENT_KEY_UP || event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        std::lock_guard<std::mutex> hold(hotkey_lock);
        if (hotkey_events.size() < 64u) hotkey_events.push_back(*event);
    }
    if (!mouse_wanted) return true;
    switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL: {
        std::lock_guard<std::mutex> hold(mouse_lock);
        if (mouse_events.size() < 256u) mouse_events.push_back(*event);
        break;
    }
    case SDL_EVENT_KEY_DOWN: { /* (typed on the menu's colour wheel) */
        std::lock_guard<std::mutex> hold(mouse_lock);
        if (menu.ColourOpen() && mouse_events.size() < 256u) mouse_events.push_back(*event);
        break;
    }
    case SDL_EVENT_DROP_FILE: { /* (a menu theme's file) */
        std::lock_guard<std::mutex> hold(mouse_lock);
        if (event->drop.data != nullptr && dropped_files.size() < 16u) dropped_files.push_back(event->drop.data);
        break;
    }
    default: break;
    }
    return true;
}

/* Where the presenter shows the menu's picture in a window (d3d_backend_show_image's place, in the window's pixels):
   the game's aspect (16:9 with widescreen, else 4:3, and 4:3 for a frame shown so: recomp_d3d_present_narrow), as large as the window allows, in its middle, black around */
recomp::sdl::MenuPlace PictureIn(SDL_Window *window, uint32_t width, uint32_t height)
{
    recomp::sdl::MenuPlace place;
    place.width = static_cast<int>(width);
    place.height = static_cast<int>(height);
    int swap_width = 0, swap_height = 0;
    if (window == nullptr || !SDL_GetWindowSizeInPixels(window, &swap_width, &swap_height) || swap_width <= 0 ||
        swap_height <= 0)
        return place;
    const char *wide = std::getenv("RECOMP_D3D_WIDESCREEN");
    const float aspect = wide != nullptr && wide[0] != '\0' && std::strcmp(wide, "0") != 0 && !recomp_d3d_present_narrow
        ? 16.0f / 9.0f : 4.0f / 3.0f;
    int x = 0, y = 0, w = swap_width, h = swap_height;
    if (static_cast<float>(swap_width) / swap_height > aspect) {
        w = static_cast<int>(swap_height * aspect + 0.5f);
        x = (swap_width - w) / 2;
    } else {
        h = static_cast<int>(swap_width / aspect + 0.5f);
        y = (swap_height - h) / 2;
    }
    place.x = static_cast<float>(x);
    place.y = static_cast<float>(y);
    place.w = static_cast<float>(w);
    place.h = static_cast<float>(h);
    return place;
}

/* Alt+Enter and F11 switch full screen (as the Full screen as choice says, sc2_crt.cpp: the window is changed at the
   next frame): taken out of SDL's queue (an event filter), Alt+Enter so that Return, player 1's Start, doesn't press
   Start too, F11 so that the presenter's own switch doesn't also happen. Not on Android (no window to switch, its pump
   on a thread). */
bool SDLCALL KeyFilter(void *, SDL_Event *event)
{
    static bool taken = false; /* (the Return taken: its letting go is taken too) */
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_F11) {
        if (!event->key.repeat) FullScreenToggle();
        return false;
    }
    if ((event->type != SDL_EVENT_KEY_DOWN && event->type != SDL_EVENT_KEY_UP) || event->key.scancode != SDL_SCANCODE_RETURN)
        return true;
    if (event->type == SDL_EVENT_KEY_DOWN && (event->key.mod & SDL_KMOD_ALT)) {
        if (!event->key.repeat) {
            FullScreenToggle();
        }
        taken = true;
        return false;
    }
    if (event->type == SDL_EVENT_KEY_UP && taken) {
        taken = false;
        return false;
    }
    return true;
}

void WatchEvents()
{
    static bool watching = false;
    if (watching) return;
    watching = true;
    SDL_AddEventWatch(MouseWatch, nullptr);
#if !defined(__ANDROID__)
    SDL_SetEventFilter(KeyFilter, nullptr);
#endif
}

void SaveBmp(const std::string &path, const std::vector<uint32_t> &pixels, uint32_t width, uint32_t height)
{
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return;
    const uint32_t row = width * 3u, padded = (row + 3u) & ~3u, size = 54u + padded * height;
    uint8_t header[54] = {'B', 'M'};
    const auto put = [&](int at, uint32_t value) { for (int i = 0; i < 4; ++i) header[at + i] = uint8_t(value >> (8 * i)); };
    put(2, size);
    put(10, 54u);
    put(14, 40u);
    put(18, width);
    put(22, height);
    header[26] = 1;
    header[28] = 24;
    put(34, padded * height);
    std::fwrite(header, 1, sizeof header, file);
    std::vector<uint8_t> line(padded, 0u);
    for (uint32_t y = height; y-- > 0u;) {
        for (uint32_t x = 0u; x < width; ++x) {
            const uint32_t p = pixels[y * width + x];
            line[x * 3u] = uint8_t(p >> 16);
            line[x * 3u + 1u] = uint8_t(p >> 8);
            line[x * 3u + 2u] = uint8_t(p);
        }
        std::fwrite(line.data(), 1, padded, file);
    }
    std::fclose(file);
}

/* A key typed (its character: letters as capitals, digits, '-', '.', ':'; '\n' Return, '\b' Backspace, 27 Esc), or 0 */
int TypedKey()
{
    static bool held[SDL_SCANCODE_COUNT];
    int typed = 0;
    for (int code = SDL_SCANCODE_A; code <= SDL_SCANCODE_PERIOD && typed == 0; ++code) {
        const bool now = KeyHeld(static_cast<uint32_t>(code));
        if (now && !held[code]) {
            if (code <= SDL_SCANCODE_Z) typed = 'A' + (code - SDL_SCANCODE_A);
            else if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) typed = '1' + (code - SDL_SCANCODE_1);
            else if (code == SDL_SCANCODE_0) typed = '0';
            else if (code == SDL_SCANCODE_RETURN) typed = '\n';
            else if (code == SDL_SCANCODE_BACKSPACE) typed = '\b';
            else if (code == SDL_SCANCODE_ESCAPE) typed = 27;
            else if (code == SDL_SCANCODE_MINUS) typed = '-';
            else if (code == SDL_SCANCODE_PERIOD) typed = '.';
            else if (code == SDL_SCANCODE_SEMICOLON) typed = ':';
        }
        held[code] = now;
    }
    return typed;
}

void LoadHotkeys()
{
    hotkeys_loaded = true;
    if (settings_path.empty()) return;
    recomp::Ini ini(settings_path);
    ini.load();
    hotkeys.Load(ini.get("menu", "hotkeys"));
}

std::vector<SDL_Event> TakeHotkeyEvents()
{
    std::vector<SDL_Event> events;
    std::lock_guard<std::mutex> hold(hotkey_lock);
    events.swap(hotkey_events);
    return events;
}

/* Why a key or button cannot be a hotkey: it plays the game */
std::string HotkeyTaken(recomp::Hotkey hotkey)
{
    const recomp::BindTable &table = BindingTable();
    for (int player = 0; player < table.players; ++player)
        for (int action = 0; action < table.count; ++action) {
            if (hotkey.key != SDL_SCANCODE_UNKNOWN && bindings.key[player][action] == hotkey.key) return "That key plays the game.";
            if (hotkey.button != SDL_GAMEPAD_BUTTON_INVALID && bindings.pad[player][action].button == hotkey.button)
                return "That button plays the game.";
        }
    return "";
}

/* In the game (the menu closed, not online): a hotkey's event steps its option, and says what it is now */
std::string HotkeyPressed(const SDL_Event &event)
{
    if (!kHotkeys) return "";
    if (!hotkeys_loaded) LoadHotkeys();
    if (OnlineInMatch() || hotkeys.Find(recomp::sdl::HotkeyOf(event)).empty()) return "";
    if (menu_features.empty()) Configure(); /* (the menu's options, for Step, before it is first opened) */
    std::string said = recomp::sdl::HotkeyPress(event, menu, hotkeys, hotkey_ids);
    for (char &c : said) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return said;
}

/* The CRT picture (the Arcade monitor page's command; recomp-common's crt_picture.h): its test grid at the menu's
   picture size in place of the game, which doesn't run meanwhile; the d-pad or the arrows move the picture, the
   shoulders or Q and E make it narrower or wider, X or Delete put it back to 0, A or Return keep it, B or Esc put
   back what it was. Each change is Switchres's mode made again once the presses stop (sc2_crt.h). */
void RunCrtPicture(RecompD3dPresenter *presenter, uint32_t width, uint32_t height)
{
    using recomp::sdl::CrtAction;
    using Result = recomp::sdl::CrtPictureAdjust::Result;
    recomp::sdl::CrtPictureAdjust adjust;
    adjust.Start(CrtGeometryNow());
    std::vector<uint32_t> grid(static_cast<size_t>(width) * height);
    /* (each action's keys and buttons, a press when one of them goes down) */
    struct Way { CrtAction action; SDL_Scancode keys[2]; SDL_GamepadButton button; };
    static const Way ways[] = {
        {CrtAction::Left, {SDL_SCANCODE_LEFT, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {CrtAction::Right, {SDL_SCANCODE_RIGHT, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {CrtAction::Up, {SDL_SCANCODE_UP, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_DPAD_UP},
        {CrtAction::Down, {SDL_SCANCODE_DOWN, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {CrtAction::Narrower, {SDL_SCANCODE_Q, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
        {CrtAction::Wider, {SDL_SCANCODE_E, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {CrtAction::Reset, {SDL_SCANCODE_DELETE, SDL_SCANCODE_BACKSPACE}, SDL_GAMEPAD_BUTTON_WEST},
        {CrtAction::Keep, {SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER}, SDL_GAMEPAD_BUTTON_SOUTH},
        {CrtAction::Cancel, {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_UNKNOWN}, SDL_GAMEPAD_BUTTON_EAST},
    };
    constexpr size_t kWays = sizeof ways / sizeof *ways;
    const auto held = [](const Way &way, uint64_t pad) {
        for (SDL_Scancode key : way.keys)
            if (key != SDL_SCANCODE_UNKNOWN && KeyHeld(key)) return true;
        return (pad >> way.button & 1u) != 0u;
    };
    bool before[kWays];
    SampleMenuKeys();
    for (size_t i = 0; i < kWays; ++i) before[i] = held(ways[i], recomp_input_host_pad_buttons()); /* (the press that chose it) */
    while (adjust.IsOpen()) {
        idle_mouse.Frame(true);
        SampleMenuKeys();
        const uint64_t pad = recomp_input_host_pad_buttons();
        for (size_t i = 0; i < kWays && adjust.IsOpen(); ++i) {
            const bool now = held(ways[i], pad);
            if (now && !before[i]) {
                const Result result = adjust.Press(ways[i].action, SDL_GetTicksNS());
                if (result == Result::Kept) {
                    recomp::sdl::SaveCrtGeometry(adjust.Now());
                    if (adjust.Applied() != adjust.Now()) CrtSetGeometry(adjust.Now());
                } else if (result == Result::Cancelled && adjust.Applied() != adjust.Was()) {
                    CrtSetGeometry(adjust.Was());
                }
            }
            before[i] = now;
        }
        recomp::sdl::CrtGeometry due;
        if (adjust.Due(SDL_GetTicksNS(), due)) CrtSetGeometry(due);
        adjust.Draw(grid.data(), static_cast<int>(width), static_cast<int>(height));
        if (recomp_d3d_presenter_show_image(presenter, grid.data(), width, height) == RECOMP_D3D_PRESENTER_CLOSED)
            recomp_stop(0, "host-window-closed");
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}

/* The wardrobe's page (sc2_suits.h), in the menu's place: a fighter's suits as pictures. The one worn is outfit 1 on
   character select; the favourites are the outfits after the game's own. */
struct SuitsPage {
    struct Box { float x, y, w, h; int suit, fighter; }; /* (suit: its place in the list) */
    static constexpr unsigned kFavouritesOnly = 1u << 30;
    size_t fighter = 0, at = 0;
    size_t row = 0; /* (the first shown) */
    int columns = 1, rows = 1;
    bool only = false; /* (Y: the favourites alone) */
    std::string note;
    std::vector<Box> boxes;
    std::vector<size_t> list; /* (the suits shown; `at` and `row` count in it) */

    void List()
    {
        list.clear();
        for (size_t i = 0; i < SuitCount(fighter); ++i)
            if (!only || SuitFavourite(fighter, i)) list.push_back(i);
        at = list.empty() ? 0u : std::min(at, list.size() - 1u);
    }
    void Go(size_t suit)
    {
        List();
        const auto found = std::find(list.begin(), list.end(), suit);
        at = found == list.end() ? 0u : static_cast<size_t>(found - list.begin());
    }

    void Show(size_t which)
    {
        fighter = which;
        Go(SuitWorn(which));
        note.clear();
    }

    /* False: back to the menu */
    bool Press(unsigned pressed)
    {
        List();
        const size_t count = list.size(), across = static_cast<size_t>(columns);
        if (pressed != 0u) note.clear();
        if (pressed & recomp::kMenuBack) return false;
        if (pressed & recomp::kMenuTabPrev) Show((fighter + SuitFighters() - 1u) % SuitFighters());
        if (pressed & recomp::kMenuTabNext) Show((fighter + 1u) % SuitFighters());
        if (pressed & kFavouritesOnly) {
            const size_t suit = at < list.size() ? list[at] : SuitWorn(fighter);
            only = !only;
            Go(suit);
            return true;
        }
        if (pressed & (recomp::kMenuTabPrev | recomp::kMenuTabNext)) return true;
        if (count == 0u) return true;
        if ((pressed & recomp::kMenuLeft) && at > 0u) --at;
        if ((pressed & recomp::kMenuRight) && at + 1u < count) ++at;
        if ((pressed & recomp::kMenuUp) && at >= across) at -= across;
        if ((pressed & recomp::kMenuDown) && at / across < (count - 1u) / across) at = std::min(at + across, count - 1u);
        const size_t suit = list[at];
        if (pressed & recomp::kMenuConfirm) {
            note = SuitName(fighter, suit) + (WearSuitNow(fighter, suit) ? " is on."
                : " is outfit 1: on at once on character select, else from the next match.");
        }
        if (pressed & recomp::kMenuDefault) {
            const bool add = !SuitFavourite(fighter, suit);
            MarkSuit(fighter, suit, add);
            if (add)
                note = SuitName(fighter, suit) + " is a favorite: outfit " + std::to_string(SuitOutfit(fighter, suit)) + " on character select.";
            else
                note = SuitName(fighter, suit) + " is no longer a favorite.";
        }
        List();
        return true;
    }

    bool Mouse(recomp::MenuMouse what, float x, float y)
    {
        if (what == recomp::MenuMouse::Back) return false;
        if (what == recomp::MenuMouse::WheelUp) return Press(recomp::kMenuUp);
        if (what == recomp::MenuMouse::WheelDown) return Press(recomp::kMenuDown);
        for (const Box &box : boxes) {
            if (x < box.x || y < box.y || x >= box.x + box.w || y >= box.y + box.h) continue;
            if (box.suit >= 0) {
                at = static_cast<size_t>(box.suit);
                if (what == recomp::MenuMouse::Click) return Press(recomp::kMenuConfirm);
            } else if (what == recomp::MenuMouse::Click) {
                Show(static_cast<size_t>(box.fighter));
            }
            return true;
        }
        return true;
    }

    void Draw(uint32_t *pixels, int width, int height)
    {
        namespace look = recomp::menu_look;
        const recomp::text::Canvas canvas{pixels, width, height};
        const look::Look style = menu.Compact() ? look::CrtLook(width, height) : look::WindowLook(width, height);
        const look::Type type{canvas, menu.Font()};
        const float u = style.crt ? style.u * 224.0f / 720.0f : style.u, dot = style.dot, line = 7 * dot;
        const float left = 24 * u, right = width - 24 * u, pad = 10 * u;
        boxes.clear();
        List();
        canvas.Fill(0, 0, static_cast<float>(width), static_cast<float>(height), style.shade);
        canvas.Fill(left - pad, 14 * u, right - left + 2 * pad, height - 28 * u, style.panel);

        /* The fighters */
        float x = left, y = 26 * u;
        const float tab = line + 16 * u;
        for (size_t i = 0; i < SuitFighters(); ++i) {
            const std::string &name = SuitFighterName(i);
            const float w = type.Width(name, dot) + 24 * u;
            if (i == fighter) canvas.Fill(x, y, w, tab, style.accent);
            type.Draw(x + 12 * u, y + 8 * u, dot, i == fighter ? style.onAccent : style.dim, name);
            boxes.push_back({x, y, w, tab, -1, static_cast<int>(i)});
            x += w + 8 * u;
        }
        const std::string total = std::string(SuitsOn() ? "" : "Off (Costume tab)   ") + std::to_string(SuitCount(fighter)) + " suits, " + std::to_string(SuitFavourites(fighter)) +
            (SuitFavourites(fighter) == 1u ? " favorite" : " favorites") +
            (SuitFavourites(fighter) > kOutfitFavourites ? " (the newest " + std::to_string(kOutfitFavourites) + " are outfits)" : "");
        const bool beside = x + type.Width(total, dot) <= right; /* (else on the line under the suits) */
        if (beside) type.Draw(right - type.Width(total, dot), y + 8 * u, dot, style.dim, total);
        y += tab + 10 * u;

        /* The suits */
        const float foot = 2 * (line + 10 * u) + 26 * u, room = height - y - foot, gap = 8 * u, label = line + 10 * u;
        rows = room > 440 * u ? 2 : 1;
        const float tall = (room - (rows - 1) * gap) / rows, picture = tall - label;
        const float wide = picture * SuitPictureWidth() / SuitPictureHeight();
        columns = std::max(1, static_cast<int>((right - left + gap) / (wide + gap)));
        const float start = left + (right - left - columns * wide - (columns - 1) * gap) / 2;
        const size_t across = static_cast<size_t>(columns), all = (list.size() + across - 1u) / across;
        if (at / across < row) row = at / across;
        if (at / across >= row + static_cast<size_t>(rows)) row = at / across - static_cast<size_t>(rows) + 1u;
        row = std::min(row, all > static_cast<size_t>(rows) ? all - static_cast<size_t>(rows) : 0u);
        for (size_t i = row * across; i < list.size() && i < (row + static_cast<size_t>(rows)) * across; ++i) {
            const size_t suit = list[i];
            const float bx = std::round(start + (i % across) * (wide + gap)), by = std::round(y + (i / across - row) * (tall + gap));
            Picture(canvas, SuitPicture(fighter, suit), bx, by, wide, picture);
            const int outfit = SuitOutfit(fighter, suit);
            const bool worn = SuitWorn(fighter) == suit;
            const std::string mark = worn ? (outfit ? "1 and " + std::to_string(outfit) : "1") : outfit ? std::to_string(outfit)
                : SuitFavourite(fighter, suit) ? "*" : "";
            if (!mark.empty()) {
                const float w = type.Width(mark, dot) + 12 * u;
                canvas.Fill(bx + wide - w, by, w, line + 12 * u, worn ? style.accent : style.strip);
                type.Draw(bx + wide - w + 6 * u, by + 6 * u, dot, worn ? style.onAccent : style.textColor, mark);
            }
            canvas.Fill(bx, by + picture, wide, label, i == at ? style.focusFill : style.strip);
            const recomp::text::Color ink = i == at ? (style.crt ? style.onAccent : style.accent) : style.textColor;
            type.Draw(bx + 5 * u, by + picture + 5 * u, dot, ink, type.Fit(SuitName(fighter, suit), dot, wide - 10 * u));
            if (i == at) look::Ring(canvas, bx - 3 * u, by - 3 * u, wide + 6 * u, tall + 6 * u, std::max(1.0f, 3 * u), style.accent);
            boxes.push_back({bx, by, wide, tall, static_cast<int>(i), -1});
        }

        /* The one chosen, and the buttons */
        y = height - foot + 6 * u;
        std::string about = note;
        if (about.empty() && list.empty()) {
            about = SuitFighterName(fighter) + " has no favorites. X makes a suit one, in the whole list (Y).";
        } else if (about.empty()) {
            const size_t suit = list[at];
            about = std::to_string(SuitNumber(fighter, suit)) + "  " + SuitName(fighter, suit);
            if (SuitWorn(fighter) == suit) about += ": worn (outfit 1)";
            else if (SuitOutfit(fighter, suit)) about += ": outfit " + std::to_string(SuitOutfit(fighter, suit));
            else if (SuitFavourite(fighter, suit)) about += ": a favorite";
        }
        const float taken = beside ? 0.0f : type.Width(total, dot) + 24 * u;
        type.Draw(left, y, dot, style.textColor, type.Fit(about, dot, right - left - taken));
        if (!beside) type.Draw(right - type.Width(total, dot), y, dot, style.dim, total);
        y += line + 10 * u;
        type.Draw(left, y, dot, style.dim, type.Fit(
            [&]() -> std::string {
                const std::string whole = only ? "A or Return: wear   X or F: take away   Y or V: every suit   LB/RB or Q/E: fighter   B: back"
                                               : "A or Return: wear   X or F: favorite   Y or V: favorites only   LB/RB or Q/E: fighter   B: back";
                if (!menu.Compact() && type.Width(whole, dot) <= right - left) return whole;
                return only ? "A wear  X take away  Y all  LB/RB fighter  B back" : "A wear  X favorite  Y favorites  LB/RB fighter  B back";
            }(), dot, right - left));
    }

private:
    /* (smaller: each pixel the average of those it covers; larger: the nearest) */
    static void Picture(const recomp::text::Canvas &canvas, const std::vector<uint32_t> &from, float x, float y, float w, float h)
    {
        const int fw = SuitPictureWidth(), fh = SuitPictureHeight(), tw = static_cast<int>(w), th = static_cast<int>(h);
        const int ox = static_cast<int>(x), oy = static_cast<int>(y);
        if (from.empty() || tw < 1 || th < 1) return;
        for (int ty = 0; ty < th; ++ty) {
            if (oy + ty < 0 || oy + ty >= canvas.height) continue;
            const int y0 = ty * fh / th, y1 = std::max(y0 + 1, (ty + 1) * fh / th);
            for (int tx = 0; tx < tw; ++tx) {
                if (ox + tx < 0 || ox + tx >= canvas.width) continue;
                const int x0 = tx * fw / tw, x1 = std::max(x0 + 1, (tx + 1) * fw / tw);
                uint32_t r = 0, g = 0, b = 0, n = 0;
                for (int sy = y0; sy < y1; ++sy)
                    for (int sx = x0; sx < x1; ++sx, ++n) {
                        const uint32_t c = from[static_cast<size_t>(sy) * fw + sx];
                        r += c & 0xFFu;
                        g += c >> 8 & 0xFFu;
                        b += c >> 16 & 0xFFu;
                    }
                canvas.pixels[static_cast<size_t>(oy + ty) * canvas.width + ox + tx] = 0xFF000000u | b / n << 16 | g / n << 8 | r / n;
            }
        }
    }
};
SuitsPage suits_page; /* (kept, with the place in it, while the game runs) */

/* The page until it is left. `script` (tests): what is left of the shot's keys, then its picture saved. */
void RunSuits(RecompD3dPresenter *presenter, const std::vector<uint32_t> &frame, uint32_t width, uint32_t height, const std::string *script)
{
    const auto held_now = [] {
        const uint64_t pad = recomp_input_host_pad_buttons();
        const auto button = [pad](SDL_GamepadButton b) { return (pad >> b & 1u) != 0u; };
        unsigned held = Held(pad);
        if (KeyHeld(SDL_SCANCODE_Q) || button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) held |= recomp::kMenuTabPrev;
        if (KeyHeld(SDL_SCANCODE_E) || button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) held |= recomp::kMenuTabNext;
        if (KeyHeld(SDL_SCANCODE_X) || KeyHeld(SDL_SCANCODE_F) || button(SDL_GAMEPAD_BUTTON_WEST)) held |= recomp::kMenuDefault;
        if (KeyHeld(SDL_SCANCODE_V) || button(SDL_GAMEPAD_BUTTON_NORTH)) held |= SuitsPage::kFavouritesOnly;
        if (CloseHeld(pad) != 0u) held |= recomp::kMenuBack;
        return held;
    };
    recomp::MenuRepeat repeat;
    std::vector<uint32_t> picture = frame;
    SampleMenuKeys();
    repeat.Step(script ? 0u : held_now()); /* (the press that chose it) */
    suits_page.fighter = std::min(suits_page.fighter, SuitFighters() - 1u);
    suits_page.List();
    suits_page.note.clear();
    suits_page.Draw(picture.data(), static_cast<int>(width), static_cast<int>(height)); /* (how many in a row) */
    size_t next = 0;
    /* (tests: SC2_TEST_SUITS_CLICK="X,Y X,Y ..." clicks there, a frame each, as fractions of the window; the script's
       other letters wait a frame) */
    const char *clicks = script ? std::getenv("SC2_TEST_SUITS_CLICK") : nullptr;
    if (clicks) mouse_wanted = true;
    for (bool open = true; open;) {
        int windows_open = 0, taken = 0, w = 0, h = 0;
        float fx, fy;
        if (clicks && std::sscanf(clicks, " %f,%f%n", &fx, &fy, &taken) == 2) {
            clicks += taken;
            SDL_Window **windows = SDL_GetWindows(&windows_open);
            if (windows && windows_open > 0 && SDL_GetWindowSize(windows[0], &w, &h)) {
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.windowID = SDL_GetWindowID(windows[0]);
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = true;
                event.button.x = fx * w;
                event.button.y = fy * h;
                SDL_PushEvent(&event);
            }
            SDL_free(windows);
        }
        idle_mouse.Frame(true);
        SampleMenuKeys();
        unsigned pressed = 0u;
        if (script && next < script->size()) {
            static const std::pair<char, unsigned> keys[] = {{'u', recomp::kMenuUp}, {'d', recomp::kMenuDown}, {'l', recomp::kMenuLeft},
                {'r', recomp::kMenuRight}, {'c', recomp::kMenuConfirm}, {'b', recomp::kMenuBack}, {'q', recomp::kMenuTabPrev},
                {'e', recomp::kMenuTabNext}, {'x', recomp::kMenuDefault}, {'y', SuitsPage::kFavouritesOnly}};
            for (const auto &key : keys)
                if (key.first == (*script)[next]) pressed = key.second;
            ++next;
        } else if (!script) {
            pressed = repeat.Step(held_now());
        }
        open = suits_page.Press(pressed);
        std::vector<SDL_Event> events;
        {
            std::lock_guard<std::mutex> hold(mouse_lock);
            events.swap(mouse_events);
        }
        for (const SDL_Event &event : events) {
            SDL_WindowID id;
            recomp::MenuMouse what;
            float px, py;
            if (event.type == SDL_EVENT_MOUSE_MOTION) {
                id = event.motion.windowID, what = recomp::MenuMouse::Move, px = event.motion.x, py = event.motion.y;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL && event.wheel.y != 0) {
                id = event.wheel.windowID, px = event.wheel.mouse_x, py = event.wheel.mouse_y;
                what = (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y) > 0 ? recomp::MenuMouse::WheelUp
                                                                                                         : recomp::MenuMouse::WheelDown;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
                id = event.button.windowID, px = event.button.x, py = event.button.y;
                what = event.button.button == SDL_BUTTON_LEFT ? recomp::MenuMouse::Click : recomp::MenuMouse::Back;
            } else {
                continue;
            }
            SDL_Window *window = SDL_GetWindowFromID(id);
            const recomp::sdl::MenuPlace place = PictureIn(window, width, height);
            if (!window || place.w <= 0 || place.h <= 0) continue;
            const float density = SDL_GetWindowPixelDensity(window), scale = density > 0 ? density : 1.0f;
            float x = 0, y = 0;
            place.ToMenu(px * scale, py * scale, x, y);
            if (!suits_page.Mouse(what, x, y)) open = false;
        }
        picture = frame;
        suits_page.Draw(picture.data(), static_cast<int>(width), static_cast<int>(height));
        if (recomp_d3d_presenter_show_image(presenter, picture.data(), width, height) == RECOMP_D3D_PRESENTER_CLOSED)
            recomp_stop(0, "host-window-closed");
        WindowUpdate();
        if (script && next >= script->size()) {
            SaveBmp(shot.path, picture, width, height);
            std::fprintf(stderr, "recomp sc2: menu picture %s\n", shot.path.c_str());
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}

void Run(bool scripted)
{
    RecompD3dPresenter *presenter = recomp_d3d8_presenter();
    uint32_t width = 0u, height = 0u;
    if (presenter == nullptr ||
        recomp_d3d_presenter_read_frame(presenter, nullptr, 0u, &width, &height) != RECOMP_D3D_PRESENTER_OK)
        return;
    std::vector<uint32_t> frame(static_cast<size_t>(width) * height), picture;
    if (recomp_d3d_presenter_read_frame(presenter, frame.data(), static_cast<uint32_t>(frame.size()), &width, &height) !=
        RECOMP_D3D_PRESENTER_OK) {
        std::fprintf(stderr, "recomp sc2: menu unavailable (no frame readback)\n");
        return;
    }
    recomp_audio_output_set_paused(1);
    if (kJoinInMenu && OnlineCanHost()) OnlineLobbyFetch();
    typing_code = false;
    if (!hotkeys_loaded) LoadHotkeys();
    TakeHotkeyEvents();
    Configure();
    /* (compact on the CRT: a page's rows all shown at once on its 480 lines, as every port's menu there) */
    menu.SetCompact(CrtShown());
    menu.SetSpeed(speed);
    suits_sure = -1;
    menu.Open();
    bool crt_picture = false;
    sc2_touch_set_menu(true);
    {
        std::lock_guard<std::mutex> hold(mouse_lock);
        mouse_events.clear();
        dropped_files.clear();
    }
    mouse_wanted = !scripted;
    /* (tests: SC2_TEST_MENU_CLICK=X,Y, below) */
    const char *test_click = scripted ? std::getenv("SC2_TEST_MENU_CLICK") : nullptr;
    unsigned frames_open = 0;
    bool lobby_shown = false;
    SampleMenuKeys();
    /* (the press that opened it is not a menu press: what is held now counts once let go and pressed again) */
    recomp::MenuRepeat repeat;
    uint64_t pad = recomp_input_host_pad_buttons();
    repeat.Step(scripted ? 0u : Held(pad));
    unsigned close_before = scripted ? 0u : CloseHeld(pad);
    size_t script = 0u;
    /* What the menu returned, done */
    const auto act = [&](const recomp::Menu::Chosen &chosen) {
        if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == suits_command) {
            const std::string rest = scripted ? shot.keys.substr(script) : std::string();
            RunSuits(presenter, frame, width, height, scripted ? &rest : nullptr);
            if (scripted) menu.Close(); /* (its picture is the page's) */
            SampleMenuKeys();
            repeat.Step(Held(recomp_input_host_pad_buttons()));
            close_before = CloseHeld(recomp_input_host_pad_buttons());
            return;
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && suits_command >= 0 && chosen.id == suits_on_command) {
            SetSuitsOn(!SuitsOn());
            Configure();
            menu.Note(SuitsOn() ? "Swimsuits are on." : "Swimsuits are off: every fighter in the game's own outfits.");
            return;
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && suits_command >= 0 && chosen.id == suits_only_command) {
            SetSuitFavouritesOnly(!SuitFavouritesOnly());
            Configure();
            menu.Note(SuitFavouritesOnly() ? "RB and the right stick: favorites only." : "RB and the right stick: every suit.");
            return;
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && suits_command >= 0 &&
            (chosen.id == suits_colours_command || chosen.id == suits_favourites_command)) {
            const bool colours = chosen.id == suits_colours_command;
            if (suits_sure != chosen.id) {
                suits_sure = chosen.id;
                menu.Note(colours ? "Choose it again to reset every custom color." : "Choose it again to clear every favorite.");
                return;
            }
            suits_sure = -1;
            const size_t many = colours ? ClearSuitColours() : ClearSuitFavourites();
            menu.Note(many == 0u ? (colours ? "No suit had custom colors." : "There were no favorites.")
                : colours ? std::to_string(many) + (many == 1u ? " suit is" : " suits are") + " in their own colors again."
                          : std::to_string(many) + (many == 1u ? " favorite" : " favorites") + " cleared.");
            return;
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kJoinCode) {
            typing_code = true;
            typed_code.clear();
            menu.Note("Code: _   (Return joins, Esc goes back)");
            while (TypedKey() != 0) {}
        } else if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id >= kJoinListed) {
            const size_t which = static_cast<size_t>(chosen.id - kJoinListed);
            if (which < listed.size() && listed[which].version != SC2_VERSION)
                menu.Note("That match is on version " + listed[which].version + "; yours is " SC2_VERSION ".");
            else if (which < listed.size()) OnlineJoin(listed[which].code);
        }
        if (chosen.kind == recomp::Menu::Chosen::Quit) recomp_stop(0, "menu-quit");
        if (chosen.kind == recomp::Menu::Chosen::Reset) StartGameAgain();
        if (chosen.kind == recomp::Menu::Chosen::ResetOptions) {
            ResetOptions();
            menu.Note("Every option is back as it first was.");
        }
        if (chosen.kind == recomp::Menu::Chosen::Save || chosen.kind == recomp::Menu::Chosen::Load) {
            /* (done at the start of the game's next frame) */
            if (chosen.kind == recomp::Menu::Chosen::Save) SaveInSlot(menu.Slot(), frame, width, height);
            else if (StateSaved(menu.Slot())) AskLoadState(menu.Slot());
            if (chosen.kind == recomp::Menu::Chosen::Load && !StateSaved(menu.Slot())) menu.Note("That slot is empty.");
            else menu.Close();
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kExportPictures) {
            const std::string folder = PicturesFolder(settings_path);
            std::string error;
            const int written = ExportPictures(folder, error);
            menu.Note(written < 0 ? error : std::to_string(written) + " pictures written to " + folder + ".");
        } else if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kShowPictures) {
            const std::string folder = PicturesFolder(settings_path);
            std::error_code fault;
            std::filesystem::create_directories(std::filesystem::u8path(folder), fault);
            OpenFolder(folder);
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kCrtPicture) {
            if (recomp::sdl::SwitchresActive()) {
                crt_picture = true;
                menu.Close();
            } else {
                menu.Note("Only with the CRT output on, in full screen on the CRT, on Windows or Linux (X11).");
            }
        }
        if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kUnlock) {
            TrainingUnlockAll();
            menu.Close();
        } else if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kUnlockWeaponMaster) {
            TrainingUnlockWeaponMaster();
            menu.Close();
        } else if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kStartOver) {
            if (TrainingStartOver()) menu.Close();
            else menu.Note("Start over: in a fight, once its round has begun.");
        } else if (chosen.kind == recomp::Menu::Chosen::Command && chosen.id == kHost) {
            /* (hosting, or stopping it; the menu closes to the game, the code on the screen) */
            if (OnlineHosting()) OnlineStopHosting();
            else OnlineHost();
            if (*OnlineNote() && !OnlineHosting()) {
                Configure();
                menu.Note(OnlineNote());
            } else {
                menu.Close();
            }
        }
    };
    while (menu.IsOpen()) {
        idle_mouse.Frame(true);
        unsigned pressed = 0u;
        SampleMenuKeys();
        pad = recomp_input_host_pad_buttons();
        /* (Quit to launcher's key or button, as the menu's Quit game; not while typing a code) */
        if (!scripted && !typing_code && menu.Listening() < 0 && QuitPressed(menu_keys)) recomp_stop(0, "quit-button");
        (void)StatePressed(); /* (read here too: a state button held as the menu closes is no press in the game) */
        if (scripted) {
            if (script < shot.keys.size()) {
                switch (shot.keys[script++]) {
                case 'u': pressed = recomp::kMenuUp; break;
                case 'd': pressed = recomp::kMenuDown; break;
                case 'l': pressed = recomp::kMenuLeft; break;
                case 'r': pressed = recomp::kMenuRight; break;
                case 'c': pressed = recomp::kMenuConfirm; break;
                case 'h': pressed = recomp::kMenuHotkey; break;
                case 'k': { /* (F3 given as the hotkey, as if pressed) */
                    SDL_Event f3{};
                    f3.type = SDL_EVENT_KEY_DOWN;
                    f3.key.scancode = SDL_SCANCODE_F3;
                    std::lock_guard<std::mutex> hold(hotkey_lock);
                    hotkey_events.push_back(f3);
                    break;
                }
                case 'q': pressed = recomp::kMenuTabPrev; break;
                case 'e': pressed = recomp::kMenuTabNext; break;
                case 'b': pressed = recomp::kMenuBack; break;
                /* (a gamepad's LB and RB, read as the player's are) */
                case 'L': pressed = Held(1ull << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); break;
                case 'R': pressed = Held(1ull << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); break;
                default: break;
                }
            }
        } else {
            pressed = repeat.Step(Held(pad));
        }
        /* (asked for a hotkey: the next key or button is the answer, Esc cancelling; none of them is a menu press) */
        bool listening = menu.Listening() >= 0;
        for (const SDL_Event &event : TakeHotkeyEvents()) {
            bool changed = false;
            if (!menu.IsOpen() || menu.Listening() < 0) continue;
            recomp::sdl::HotkeyListen(event, menu, hotkeys, hotkey_ids, HotkeyTaken, changed);
            if (changed && !settings_path.empty()) {
                recomp::Ini ini(settings_path);
                ini.load();
                ini.set("menu", "hotkeys", hotkeys.Save());
                ini.save();
            }
        }
        if (listening) {
            pressed = 0u;
            repeat.Step(0u);
        }
        /* (Esc, F1, Guide... close it from any page; not while typing a code, where Esc goes back to the menu) */
        const unsigned close_held = scripted || listening || menu.Listening() >= 0 ? 0u : CloseHeld(pad);
        const unsigned close_pressed = close_held & ~close_before;
        close_before = close_held;
        if (close_pressed != 0u && !typing_code) {
            menu.Close();
            break;
        }
        /* (typing a code to join: the keys are the code's; Return joins, Esc goes back to the menu) */
        if (typing_code) {
            pressed = 0u;
            const int typed = TypedKey();
            if (typed == '\n' && !typed_code.empty()) OnlineJoin(typed_code);
            if (typed == 27) {
                typing_code = false;
                menu.Note("");
            } else {
                if (typed == '\b' && !typed_code.empty()) typed_code.pop_back();
                else if (typed > ' ' && typed_code.size() < 40u) typed_code += static_cast<char>(typed);
                menu.Note("Code: " + typed_code + "_   (Return joins, Esc goes back)");
            }
        }
        /* (the lobby's matches, once they have come) */
        std::vector<OpenMatch> now;
        if (!typing_code && !lobby_shown && kJoinInMenu && OnlineCanHost() && ++frames_open % 15u == 0u && OnlineLobby(now)) {
            lobby_shown = true;
            Configure();
        }
        /* (the mouse: over a row chooses it, a click confirms, the right button goes back, the wheel goes up and down) */
        std::vector<SDL_Event> events;
        std::vector<std::string> dropped;
        {
            std::lock_guard<std::mutex> hold(mouse_lock);
            events.swap(mouse_events);
            dropped.swap(dropped_files);
        }
        for (const std::string &file : dropped) {
            SDL_Event event{};
            event.type = SDL_EVENT_DROP_FILE;
            event.drop.data = file.c_str();
            if (menu.IsOpen() && !typing_code) recomp::sdl::ThemeDropped(event, menu);
        }
        for (const SDL_Event &event : events) {
            if (!menu.IsOpen() || typing_code) break;
            const SDL_WindowID id = event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.windowID
                : event.type == SDL_EVENT_MOUSE_WHEEL                     ? event.wheel.windowID
                : event.type == SDL_EVENT_KEY_DOWN                        ? event.key.windowID
                                                                          : event.button.windowID;
            SDL_Window *window = SDL_GetWindowFromID(id);
            recomp::Menu::Chosen chosen;
            if (recomp::sdl::MouseEvent(event, window, PictureIn(window, width, height), menu, chosen)) act(chosen);
        }
        /* (after what was typed: a key typed on the colour wheel, E or Backspace, is then not the menu's button too) */
        act(menu.Buttons(pressed));
        picture = frame;
        if (menu.IsOpen()) menu.Draw(picture.data(), static_cast<int>(width), static_cast<int>(height));
        const RecompD3dPresenterError shown = recomp_d3d_presenter_show_image(presenter, picture.data(), width, height);
        if (shown == RECOMP_D3D_PRESENTER_CLOSED) recomp_stop(0, "host-window-closed");
        WindowUpdate(); /* (Alt+Enter or F11 with the menu up) */
        /* (tests: SC2_TEST_MENU_CLICK=X,Y clicks the window there, as fractions of its width and height, once the menu is drawn:
           the mouse's way through SDL's queue, the event watch and PictureIn) */
        if (test_click != nullptr) {
            const char *click = test_click;
            test_click = nullptr;
            int count = 0;
            SDL_Window **windows = SDL_GetWindows(&count);
            int w = 0, h = 0;
            if (windows != nullptr && count > 0 && SDL_GetWindowSize(windows[0], &w, &h)) {
                float fx = 0.5f, fy = 0.5f;
                std::sscanf(click, "%f,%f", &fx, &fy);
                mouse_wanted = true;
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.windowID = SDL_GetWindowID(windows[0]);
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = true;
                event.button.x = fx * w;
                event.button.y = fy * h;
                SDL_PushEvent(&event);
                std::fprintf(stderr, "recomp sc2: test click at %.0f,%.0f of %dx%d\n", event.button.x, event.button.y, w, h);
            }
            SDL_free(windows);
        }
        if (scripted && menu.IsOpen() && script >= shot.keys.size()) {
            SaveBmp(shot.path, picture, width, height);
            std::fprintf(stderr, "recomp sc2: menu picture %s\n", shot.path.c_str());
            menu.Close();
        }
        /* (a frame's time where the swapchain does not wait, a hidden window) */
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    mouse_wanted = false;
    if (crt_picture) RunCrtPicture(presenter, width, height);
    sc2_touch_set_menu(false);
    speed = menu.Speed() < 0 ? kFullSpeed : menu.Speed();
    /* The press that closed it does not reach the game (nor Start, of Start and Back). */
    const auto any_held = [] {
        const uint64_t now = recomp_input_host_pad_buttons();
        return Held(now) != 0u || CloseHeld(now) != 0u || (now >> SDL_GAMEPAD_BUTTON_START & 1u) != 0u ||
            (now >> SDL_GAMEPAD_BUTTON_BACK & 1u) != 0u;
    };
    for (int frames = 0; !scripted && any_held() && frames < 120; ++frames) {
        recomp_d3d_presenter_show_image(presenter, frame.data(), width, height);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        SampleMenuKeys();
    }
    menu_sampling = false;
    CrtMenu(); /* (the menu's time not the game's: the CRT's steering starts again) */
    recomp_audio_output_set_paused(0);
}

/* For finding the game's state: SC2_RAM_DUMP=DIR and SC2_RAM_DUMP_AT=N,N,... save
   all of RAM at those Swaps as DIR/ram-N.bin. */
void DumpRam(uint32_t swap_counter)
{
    static const char *dir = std::getenv("SC2_RAM_DUMP");
    static const char *at = std::getenv("SC2_RAM_DUMP_AT");
    if (dir == nullptr || at == nullptr) return;
    for (const char *p = at; *p != '\0';) {
        char *end;
        const unsigned long n = std::strtoul(p, &end, 10);
        if (end == p) break;
        if (n == swap_counter) {
            const std::string path = std::string(dir) + "/ram-" + std::to_string(n) + ".bin";
            if (std::FILE *file = std::fopen(path.c_str(), "wb")) {
                std::fwrite(recomp_memory(0u, RECOMP_XBOX_RAM_SIZE), 1, RECOMP_XBOX_RAM_SIZE, file);
                std::fclose(file);
                std::fprintf(stderr, "recomp sc2: RAM %s\n", path.c_str());
            }
        }
        p = *end == ',' ? end + 1 : end;
    }
}

/* Whether the player has given a key to the game (then it does only that) */
bool KeyBound(SDL_Scancode code)
{
    const recomp::BindTable &table = BindingTable();
    for (int player = 0; player < table.players; ++player)
        for (int action = 0; action < table.count; ++action)
            if (bindings.key[player][action] == code) return true;
    return false;
}

/* A key's press (held now, not at the last Swap) that the game has not been given */
bool Pressed(SDL_Scancode code)
{
    static bool held[SDL_SCANCODE_COUNT];
    const bool now = recomp_input_scancode_held(code) && !KeyBound(code);
    const bool pressed = now && !held[code];
    held[code] = now;
    return pressed;
}

/* The keys while playing (not in an online match): F5 saves a state in the slot, F9 loads it, F6 and F7 choose the
   slot before or after (or the keys and buttons the player chose for them: Controllers); Backspace starts the round
   over; - and = slow the game down and speed it up again. */
void PlayKeys()
{
    /* (read every frame, online too, so a press held through a match is not one afterwards) */
    unsigned press = StatePressed();
    if (OnlineInMatch() || OnlineHosting()) return;
    char note[96];
    if (Pressed(SDL_SCANCODE_F5)) press |= recomp::kStateSave;
    if (Pressed(SDL_SCANCODE_F9)) press |= recomp::kStateLoad;
    const bool before = Pressed(SDL_SCANCODE_F6), after = Pressed(SDL_SCANCODE_F7);
    if (before) press |= recomp::kStateSlotPrev;
    if (after) press |= recomp::kStateSlotNext;
    if (press != 0u) {
        if (menu_features.empty()) Configure(); /* (the menu's words for SlotLine, before it is first opened) */
        const int slot = menu.Slot();
        if (press & recomp::kStateSave) {
            /* (the picture: the presenter's last frame) */
            std::vector<uint32_t> frame;
            uint32_t width = 0u, height = 0u;
            RecompD3dPresenter *presenter = recomp_d3d8_presenter();
            if (presenter != nullptr &&
                recomp_d3d_presenter_read_frame(presenter, nullptr, 0u, &width, &height) == RECOMP_D3D_PRESENTER_OK) {
                frame.resize(static_cast<size_t>(width) * height);
                if (recomp_d3d_presenter_read_frame(presenter, frame.data(), static_cast<uint32_t>(frame.size()), &width,
                        &height) != RECOMP_D3D_PRESENTER_OK)
                    frame.clear();
            }
            SaveInSlot(slot, frame, width, height);
            std::snprintf(note, sizeof note, "State %d saved", slot);
            TrainingNote(note);
        } else if (press & recomp::kStateLoad) {
            if (StateSaved(slot)) AskLoadState(slot);
            else {
                std::snprintf(note, sizeof note, "State %d is empty", slot);
                TrainingNote(note);
            }
        } else if (press & (recomp::kStateSlotPrev | recomp::kStateSlotNext)) {
            menu.SetSlot(slot + (press & recomp::kStateSlotNext ? 1 : -1));
            std::string line = menu.SlotLine(menu.Slot());
            for (char &c : line) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            TrainingNote(line.c_str());
        }
    }
    if (Pressed(SDL_SCANCODE_BACKSPACE)) TrainingStartOver();
    const bool slower = Pressed(SDL_SCANCODE_MINUS), faster = Pressed(SDL_SCANCODE_EQUALS);
    if (slower || faster) {
        speed = std::max(0, std::min(kSpeedCount - 1, speed + (faster ? 1 : -1)));
        std::snprintf(note, sizeof note, "Speed: %s", recomp::layout::SpeedOf(speed).name);
        TrainingNote(note);
    }
}

/* The opening skipped by a press (Start, A, B, Return, Space), or by --skip-intro (tests, online play). The movie
   (scene 11) ends as a finished one does (sc2_hooks.c, movie_scene_update). Each logo scene (1, then 29) has an
   update (at +0x18 of the scene's task, [0x39871C]) that steps through its loading (+0x5C), then shows its logo for
   so many frames counted at +0x44 and goes on: the count is put past its end once the loading is done (logos_skipped
   keeps a press made while it loads, until it has). */
bool test_skip; /* (SC2_TEST_KEYS skip: a press) */
bool logos_skipped;

void SkipOpening()
{
    enum : uint32_t { kMovie = 11u };
    /* (the two logo scenes: their update, the step at +0x5C from which the logo shows, the frames it shows) */
    static const struct { uint32_t update, ready, frames; } kLogos[] = {{0x0004fef0u, 10u, 0x78u}, {0x00050190u, 1u, 0xb4u}};
    const uint64_t pad = recomp_input_host_pad_buttons();
    const bool held = recomp_input_scancode_held(SDL_SCANCODE_RETURN) || recomp_input_scancode_held(SDL_SCANCODE_SPACE) ||
        (pad >> SDL_GAMEPAD_BUTTON_START & 1u) || (pad >> SDL_GAMEPAD_BUTTON_SOUTH & 1u) ||
        (pad >> SDL_GAMEPAD_BUTTON_EAST & 1u);
    static bool held_before = true;
    const bool pressed = (held && !held_before) || test_skip;
    held_before = held;
    test_skip = false;
    const uint32_t current = *recomp_memory_u32(0x398700u);
    if (current == kMovie && pressed) sc2_movie_skip = 1;
    const uint32_t task = *recomp_memory_u32(0x39871Cu);
    const uint32_t update = task != 0u && (current == 1u || current == 29u) ? *recomp_memory_u32(task + 0x18u) : 0u;
    for (const auto &logo : kLogos) {
        if (update != logo.update) continue;
        if (pressed || recomp_skip_intro) logos_skipped = true;
        uint32_t *shown = recomp_memory_u32(task + 0x44u);
        if (logos_skipped && *recomp_memory_u32(task + 0x5cu) >= logo.ready && *shown <= logo.frames) {
            *shown = logo.frames + 1u;
            std::fprintf(stderr, "recomp sc2: the logos skipped (scene %u)\n", current);
        }
        return;
    }
    logos_skipped = false;
}

/* The game's window is made by the shared runtime (third_party/doa2u-re), which sets no icon: this gives each window
   the app's (assets/icon) the first time it is seen (the task bar's, the dock's while it runs, a Linux desktop's) */
void SetWindowIcons(uint32_t swap_counter)
{
    static std::vector<SDL_WindowID> done;
    if (!done.empty() && swap_counter % 60u != 0u) return;
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    for (int i = 0; windows != nullptr && i < count; ++i) {
        const SDL_WindowID id = SDL_GetWindowID(windows[i]);
        if (std::find(done.begin(), done.end(), id) != done.end()) continue;
        recomp::sdl::SetWindowIcon(windows[i], kIconPng, kIconPngSize);
        done.push_back(id);
    }
    SDL_free(windows);
}

void OnPresent(uint32_t swap_counter)
{
    SetWindowIcons(swap_counter);
    WatchEvents();
    idle_mouse.Frame(false); /* (the game takes no mouse; the menu's own loops keep it) */
    ReadShaderParameters();  /* (a new shader's kept settings) */
    DumpRam(swap_counter);
    SkipOpening();
    ApplyTraining(swap_counter);
    PlayKeys();
    /* Hotkeys: a key or button given to an option steps it, and the note says what it is now */
    for (const SDL_Event &event : TakeHotkeyEvents()) {
        const std::string said = HotkeyPressed(event);
        if (!said.empty()) TrainingNote(said.c_str());
    }
    /* (tests: SC2_TEST_KEYS=SWAP:WHAT,... does at those Swaps what a key or the menu would: save, load (slot 1),
       over (start over), record, replay, slow, fast (2x), turbo (8x), full (speed), pause, unlock, endless, skip: a press, hud: the HUD hidden or shown,
       start: Start held on controller 1 for six reads, hd: HD textures on or off, shot: a screenshot, suits: swimsuits on or off,
       colours, favourites: every one cleared) */
    if (const char *keys = std::getenv("SC2_TEST_KEYS")) {
        for (const char *p = keys; *p;) {
            char *end;
            const unsigned long at = std::strtoul(p, &end, 10);
            if (*end != ':') break;
            const char *what = end + 1;
            const char *next = std::strchr(what, ',');
            const std::string action(what, next ? next - what : std::strlen(what));
            if (at == swap_counter) {
                std::fprintf(stderr, "recomp sc2: test key %u %s\n", swap_counter, action.c_str());
                if (action == "save") AskSaveState(menu.Slot());
                else if (action == "load") AskLoadState(menu.Slot());
                else if (action == "over") TrainingStartOver();
                else if (action == "record") TrainingState().dummy = Dummy::Record;
                else if (action == "replay") TrainingState().dummy = Dummy::Replay;
                else if (action == "slow") speed = 1;
                else if (action == "fast") speed = 8;
                else if (action == "turbo") speed = kSpeedCount - 1;
                else if (action == "full") speed = kFullSpeed;
                else if (action == "pause") recomp_scene_freeze_set(true);
                else if (action == "unlock") TrainingUnlockAll();
                else if (action == "unlockwm") TrainingUnlockWeaponMaster();
                else if (action == "endless") TrainingState().endless = !TrainingState().endless;
                else if (action == "skip") test_skip = true;
                else if (action == "start") test_start_reads = 6;
                else if (action == "hud") recomp_scene_freeze_set_overlay_hidden(!recomp_scene_freeze_overlay_hidden());
                else if (action == "hotkey") { /* (F3 pressed in the game) */
                    SDL_Event f3{};
                    f3.type = SDL_EVENT_KEY_DOWN;
                    f3.key.scancode = SDL_SCANCODE_F3;
                    std::fprintf(stderr, "recomp sc2: hotkey F3: %s\n", HotkeyPressed(f3).c_str());
                }
                else if (action == "shot") recomp_screenshot_request();
                else if (action == "suits") SetSuitsOn(!SuitsOn());
                else if (action == "only") SetSuitFavouritesOnly(!SuitFavouritesOnly());
                else if (action == "colours") std::fprintf(stderr, "recomp sc2: %zu colours cleared\n", ClearSuitColours());
                else if (action == "favourites") std::fprintf(stderr, "recomp sc2: %zu favourites cleared\n", ClearSuitFavourites());
                else if (action == "hd") ApplyTextures(settings_path, !TexturesHd(), TexturesDump());
            }
            p = next ? next + 1 : end + std::strlen(end);
        }
    }
    /* (slower: each frame shown for longer; faster: some frames not shown, GameSpeed) */
    if (speed < kFullSpeed && !OnlineInMatch()) {
        const recomp::layout::Speed one = recomp::layout::SpeedOf(speed);
        std::this_thread::sleep_for(std::chrono::microseconds(16667 * (one.ticks - one.frames) / one.frames));
    }
    if (export_present != 0u && swap_counter == export_present) {
        const std::string folder = export_folder.empty() ? PicturesFolder(settings_path) : export_folder;
        std::string error;
        const int written = ExportPictures(folder, error);
        if (written < 0) std::fprintf(stderr, "recomp sc2: export pictures: %s\n", error.c_str());
        else std::fprintf(stderr, "recomp sc2: export pictures: %d written to %s\n", written, folder.c_str());
        recomp_stop(written < 0 ? 1 : 0, "export-pictures");
        return;
    }
    static bool held_before = true; /* (a key held at the start does not open it) */
    if (shot.present != 0u && swap_counter == shot.present) {
        Run(true);
        return;
    }
    const bool held = OpenHeld();
    if (held && !held_before) Run(false);
    held_before = OpenHeld();
}

} // namespace

int test_start_reads;

bool textures_hd = false, textures_dump = false;   // (ApplyTextures)

void ApplyTextures(const std::string &settings_path, bool hd, bool dump)
{
    textures_hd = hd;
    textures_dump = dump;
    if (settings_path.empty()) {
        recomp_d3d_textures_configure(nullptr, nullptr);   // (RECOMP_TEXTURES, RECOMP_TEXTURE_DUMP)
        return;
    }
    const std::filesystem::path folder = std::filesystem::u8path(settings_path).parent_path();
    recomp_d3d_textures_configure(hd ? (folder / "textures").u8string().c_str() : nullptr,
        dump ? (folder / "textures-dump").u8string().c_str() : nullptr);
}

bool TexturesHd() { return textures_hd; }
bool TexturesDump() { return textures_dump; }

double GameSpeed()
{
    const recomp::layout::Speed one = recomp::layout::SpeedOf(speed);
    return OnlineInMatch() ? 1.0 : static_cast<double>(one.frames) / one.ticks;
}

void SetShader(int choice)
{
    shader_choice = choice;
    shader_asked_key = ShaderKey(choice, settings_path);
    recomp_d3d_set_shader_preset(ShaderPreset(choice, settings_path).c_str());
}

void ExportPicturesAt(const std::string &spec)
{
    const size_t colon = spec.find(':');
    export_present = static_cast<uint32_t>(std::strtoul(spec.substr(0, colon).c_str(), nullptr, 10));
    export_folder = colon == std::string::npos ? std::string() : spec.substr(colon + 1u);
}

void InstallMenu(const std::string &settingsPath, const std::string &shotSpec)
{
    settings_path = settingsPath;
    /* (the menu's colours, its cog: kept beside the launcher's settings; Android has no desktop to show their folder on) */
#ifdef __ANDROID__
    recomp::KeepTheme(settingsPath);
#else
    recomp::KeepTheme(settingsPath, recomp::sdl::OpenFolder);
#endif
    const recomp::BindTable &table = BindingTable();
    bindings = settingsPath.empty() ? recomp::DefaultBindings(table) : recomp::LoadBindings(settingsPath, table);
    for (int player = 0; player < table.players; ++player) {
        for (int action = 0; action < table.count; ++action) {
            if (bindings.key[player][action] == SDL_SCANCODE_ESCAPE) escape_free = false;
            if (bindings.pad[player][action].button == SDL_GAMEPAD_BUTTON_BACK) back_free = false;
        }
    }
    if (!shotSpec.empty()) {
        const size_t first = shotSpec.find(':'), second = shotSpec.find(':', first + 1u);
        if (first != std::string::npos && second != std::string::npos) {
            shot.present = static_cast<uint32_t>(std::strtoul(shotSpec.substr(0, first).c_str(), nullptr, 10));
            shot.keys = shotSpec.substr(first + 1u, second - first - 1u);
            shot.path = shotSpec.substr(second + 1u);
        }
    }
    recomp_d3d_present_hook = OnPresent;
}

} // namespace sc2
