/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sc2_settings.h"
#include "../recomp-common/arcade_sdl.h"
#include "../recomp-common/borderless.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iterator>

namespace sc2 {

namespace {

enum : unsigned { kScaleChoices = 7 };
constexpr unsigned kScales[kScaleChoices] = {1u, 2u, 3u, 4u, 5u, 6u, 8u};

/* The controls (the stick clicks left out); sc2_input.cpp gives each to the
   runtime by its name. */
struct Control {
    const char *name, *title;
    SDL_Scancode key;          /* player 1's usual key */
    recomp::PadInput pad;      /* each player's usual button or trigger */
};

/* The game's default button setup: X horizontal, Y vertical, B kick, A
   guard. The usual keys are the runtime's built-in ones. */
const Control kControls[] = {
    {"up", "Up", SDL_SCANCODE_UP, {SDL_GAMEPAD_BUTTON_DPAD_UP, -1}},
    {"down", "Down", SDL_SCANCODE_DOWN, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1}},
    {"left", "Left", SDL_SCANCODE_LEFT, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}},
    {"right", "Right", SDL_SCANCODE_RIGHT, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1}},
    {"x", "X: horizontal attack", SDL_SCANCODE_A, {SDL_GAMEPAD_BUTTON_WEST, -1}},
    {"y", "Y: vertical attack", SDL_SCANCODE_S, {SDL_GAMEPAD_BUTTON_NORTH, -1}},
    {"b", "B: kick", SDL_SCANCODE_X, {SDL_GAMEPAD_BUTTON_EAST, -1}},
    {"a", "A: guard", SDL_SCANCODE_Z, {SDL_GAMEPAD_BUTTON_SOUTH, -1}},
    {"black", "Black", SDL_SCANCODE_W, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}},
    {"white", "White", SDL_SCANCODE_Q, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1}},
    {"ltrigger", "Left trigger", SDL_SCANCODE_E, {-1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}},
    {"rtrigger", "Right trigger", SDL_SCANCODE_R, {-1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}},
    {"start", "Start", SDL_SCANCODE_RETURN, {SDL_GAMEPAD_BUTTON_START, -1}},
    /* Unbound unless chosen: a gamepad's Back opens the in-game menu (sc2_menu.cpp). */
    {"back", "Back", SDL_SCANCODE_UNKNOWN, {-1, -1}},
    /* Unbound unless chosen: save states without the menu (sc2_input.cpp's StatePressed; F5, F9, F6 and F7 always do). */
    {recomp::kStateActions[0].name, recomp::kStateActions[0].title, SDL_SCANCODE_UNKNOWN, {-1, -1}},
    {recomp::kStateActions[1].name, recomp::kStateActions[1].title, SDL_SCANCODE_UNKNOWN, {-1, -1}},
    {recomp::kStateActions[2].name, recomp::kStateActions[2].title, SDL_SCANCODE_UNKNOWN, {-1, -1}},
    {recomp::kStateActions[3].name, recomp::kStateActions[3].title, SDL_SCANCODE_UNKNOWN, {-1, -1}},
    /* Last, unbound unless chosen: recomp-common's Quit to launcher (sc2_input.cpp's QuitPressed). */
    {recomp::kQuitAction.name, recomp::kQuitAction.title, SDL_SCANCODE_UNKNOWN, {-1, -1}},
};
constexpr int kControlCount = static_cast<int>(sizeof kControls / sizeof kControls[0]);

/* The Shader feature's presets, after Off, from RetroArch's slang-shaders (cps2recomp's Display page's): in shaders/
   beside the game (tools/shaders.sh copies them and what they use, tools/shaders.py reads this table). */
const char *const kShaderPresets[] = {
    "crt/crt-geom-mini.slangp", "crt/crt-lottes.slangp", "crt/crt-royale.slangp", "crt/crt-guest-advanced-fast.slangp",
    "crt/zfast-crt.slangp",
    "cathode/cathode.slangp", "retro-crisis/crt-dos-clean.slangp", "retro-crisis/crt-dos-dirty.slangp",
    "retro-crisis/crt-dos-scanlines.slangp",
    "scanlines/scanline-fract.slangp", "pixel-art-scaling/sharp-bilinear-scanlines.slangp",
    "scanlines/ossc.slangp", "edge-smoothing/xbrz/xbrz-freescale-multipass.slangp",
    "edge-smoothing/scalefx/scalefx.slangp",
};
constexpr int kPresetCount = static_cast<int>(sizeof kShaderPresets / sizeof kShaderPresets[0]);
constexpr int kPlayers = 2;

/* The fighters with both voices (the program's own list, 0x19F474), by character */
const struct Voice {
    int character;
    const char *name, *title;
} kVoices[] = {
    {18, "voice_astaroth", "Astaroth"}, {23, "voice_cassandra", "Cassandra"}, {20, "voice_cervantes", "Cervantes"},
    {11, "voice_ivy", "Ivy"}, {12, "voice_kilik", "Kilik"}, {4, "voice_maxi", "Maxi"}, {2, "voice_mina", "Mina"},
    {1, "voice_mitsurugi", "Mitsurugi"}, {17, "voice_nightmare", "Nightmare"}, {21, "voice_raphael", "Raphael"},
    {6, "voice_sophitia", "Sophitia"}, {29, "voice_spawn", "Spawn"}, {3, "voice_taki", "Taki"}, {22, "voice_talim", "Talim"},
    {13, "voice_xianghua", "Xianghua"}, {15, "voice_yoshimitsu", "Yoshimitsu"}, {26, "voice_yunsung", "Yunsung"},
};

std::vector<recomp::FeatureInfo> WithVoices(std::vector<recomp::FeatureInfo> features)
{
    for (const Voice &voice : kVoices)
        features.push_back({voice.name, "Voices", voice.title,
            std::string(voice.title) + "'s voice. Changes the next time the fighter loads. Online matches use the game setting.",
            0, {"Game setting", "Japanese", "English"}});
    return features;
}

} // namespace

const std::vector<recomp::FeatureInfo> &Features()
{
    static const std::vector<recomp::FeatureInfo> features = WithVoices({
        {"resolution", "Graphics", "Resolution", "Draws the game at a multiple of the Xbox's 640x480. Above 4x needs a fast graphics card: 6x and 8x are "
            "for a 4K screen.",
            recomp::kFeatureEnhanced | recomp::kFeatureLauncher, {"Original (640x480)", "2x (1280x960)", "3x (1920x1440)", "4x (2560x1920)",
                "5x (3200x2400)", "6x (3840x2880)", "8x (5120x3840)"}},
        {"anisotropy", "Graphics", "Anisotropic filtering",
            "Keeps textures seen at a slant sharp: the floor and walls further off. Costs almost nothing. "
            "Takes effect when the game starts.",
            recomp::kFeatureLauncher, {"Off", "2x", "4x", "8x", "16x"}},
        {"anti_aliasing", "Graphics", "Anti-aliasing",
            "Smooths the jagged edges of the fighters and the stage. MSAA: the edges drawn several times, the cleanest; "
            "8x needs a fast graphics card, more so with a high Resolution. SMAA: the finished picture's edges found "
            "and blended, cheap, a little softer. Takes effect when the game starts.",
            recomp::kFeatureLauncher, {"Off", "MSAA 2x", "MSAA 4x", "MSAA 8x", "SMAA"}},
#ifdef _WIN32
        /* (Windows alone: elsewhere SDL_GPU draws with the system's one API, Metal or Vulkan; the runner hands the
           choice to the runtime as RECOMP_D3D_RENDERER, d3d_presenter_dual.cpp) */
        {"renderer", "Graphics", "Renderer",
            "How the game is drawn. Vulkan: the usual one. Direct3D 11: for a graphics card or driver that has "
            "trouble with Vulkan. If the one chosen cannot start, the other is used. The Shader feature "
            "draws with Vulkan only. Takes effect when the game starts.",
            recomp::kFeatureLauncher, {"Vulkan", "Direct3D 11"}},
#endif
        {"shader", "Graphics", "Shader",
            "The picture drawn through one of RetroArch's shaders, at the Xbox's 480 lines whatever the resolution. "
            "CRT Geom: a curved monitor. CRT Lottes and CRT Guest: flat monitors, sharp and bright. CRT Royale: the closest "
            "to a real monitor's glass and the slowest. CRT Light: lines and a faint mask, for a slow computer. "
            "Cathode (by Jeffrey Wilbur): a good slot-mask TV, which blends dithered shadows as one did. "
            "CRT DOS (by Retro Crisis, for a 4K screen): a sharp computer monitor, "
            "clean, dirty (softer, the colours bleeding) or with scanlines. "
            "Scanlines: the lines alone, light, strong or as an OSSC draws them. xBRZ and ScaleFX: edges made smooth "
            "lines and curves. Your own: the first .slangp preset in the shaders folder beside the game's settings. "
            "The in-game menu is drawn over it without the shader.",
            0, {"Off", "CRT Geom", "CRT Lottes", "CRT Royale", "CRT Guest", "CRT Light",
                "Cathode", "CRT DOS: clean", "CRT DOS: dirty", "CRT DOS: scanlines", "Scanlines: light",
                "Scanlines: strong", "Scanlines: OSSC", "xBRZ", "ScaleFX", "Your own"},
            /* (kept by name since the CRT DOS presets came in among them: a saved number means what it did) */
            {"off", "crt", "crt-lottes", "crt-royale", "crt-guest", "crt-light",
             "cathode", "crt-dos-clean", "crt-dos-dirty", "crt-dos-scanlines",
             "scanlines-light", "scanlines-strong", "scanlines-ossc", "xbrz", "scalefx", "your-own"},
            {"off", "crt", "crt-lottes", "crt-royale", "crt-guest", "crt-light",
             "scanlines-light", "scanlines-strong", "scanlines-ossc", "xbrz", "scalefx", "your-own"}},
        {"hd_textures", "Graphics", "HD textures",
            "The textures in the textures folder beside the game's settings drawn in place of the game's own: an HD "
            "pack imported on the launcher's Textures page, or your own (named as Dump textures names them).",
            recomp::kFeatureEnhanced | recomp::kFeatureLauncher, {}},
        {"texture_dump", "Graphics", "Dump textures",
            "Each texture the game draws written once to textures-dump beside the game's settings, named by its "
            "pixels, for making a pack: an image of the same name (a DDS, any size) in the textures folder takes its "
            "place.",
            recomp::kFeatureLauncher, {}},
        {"language", "Game", "Language",
            "The language of the game's text: menus, profiles and messages. Only the European disc (Europe, Australia) "
            "has other languages, so this is offered only with it. Takes effect when the game starts.",
            recomp::kFeatureLauncher, {"English", "Deutsch", "Fran\u00e7ais", "Espa\u00f1ol", "Italiano"}},
        {"mono_sound", "Sound", "Mono sound",
            "Left and right played together, the same in both ears, so that with one earbud in you hear everything (the "
            "game puts sounds left or right by where they are). Off: stereo, as the Xbox plays it. Not with Surround sound.",
            0, {}},
        {"surround", "Sound", "Surround sound",
            "5.1 sound, as the Xbox gave it with its dashboard set to surround and Dolby Digital: the game puts each "
            "fighter's and stage's sounds front or back by where they are. Off: stereo, as with the dashboard's "
            "stereo setting. Needs 5.1 speakers (with stereo ones the system folds it back down). Takes effect when "
            "the game starts.",
            recomp::kFeatureLauncher, {}},
#ifndef __ANDROID__
        /* (an arcade monitor or a TV of 15 kHz, as every port has it: sc2_crt.cpp, recomp-common's arcade_screen.h. Set
           on the launcher, so a mode the monitor can't take is never chosen while playing) */
        {"crt_output", "Arcade monitor", "CRT output",
            "For a TV or an arcade monitor of 15 kHz (CRT Emudriver on Windows, or a desktop at 15 kHz). The game goes "
            "full screen on the CRT at the Xbox's own 640 x 480, interlaced, at 59.94 Hz, as the Xbox sent it to a TV: "
            "on Windows the mode is made as the game starts, as GroovyMAME does, with nothing to install beforehand; "
            "elsewhere a mode the system lists, or the desktop's own. The game is synced to the CRT and drawn at 640 x "
            "480 whatever the Resolution. TV: the ranges of a consumer TV. Arcade monitor: of a standard-resolution "
            "arcade monitor. Takes effect when the game starts.",
            recomp::kFeatureLauncher, {std::begin(recomp::sdl::kCrtOutputNames), std::end(recomp::sdl::kCrtOutputNames)}},
        {"crt_display", "Arcade monitor", "CRT screen", recomp::sdl::kCrtScreenDescription, recomp::kFeatureLauncher,
            {std::begin(recomp::sdl::kCrtScreenNames), std::end(recomp::sdl::kCrtScreenNames)}},
#endif
#ifndef __ANDROID__
        /* (the window's, set on the launcher with the Resolution: recomp-common's borderless.h; sc2_crt.cpp) */
        {recomp::sdl::kBorderlessFeature, "Graphics", recomp::sdl::kBorderlessName,
            recomp::sdl::BorderlessDescription("F11 and Alt+Enter", true), recomp::kFeatureLauncher,
            {std::begin(recomp::sdl::kBorderlessChoices), std::end(recomp::sdl::kBorderlessChoices)}},
#endif
        {"full_height", "Graphics", "Fill the screen's height",
            "The picture without the Xbox's black bars at its top and bottom, its 448 lines over the whole height as "
            "the GameCube and PS2 versions show them (a little taller). Off: as the Xbox shows it.", 0, {}},
        {"chest_motion", "Graphics", "Chest movement",
            "How far the fighters' chests move, in the costumes with chest physics (all but Talim's). Normal: as the game "
            "has it. Online matches always use the game's own.", 0,
            {"Normal (1x)", "1/4x", "1/2x", "2x", "3x", "4x"}},
        {"chest_size", "Graphics", "Chest size",
            "How large the fighters' chests are, in the costumes with chest physics (all but Talim's): seen at once, with "
            "what they wear. 100%: as they are. Online matches always use the game's own.", 0,
            {"100%", "70%", "75%", "80%", "85%", "90%", "95%", "105%", "110%", "115%", "120%", "125%", "130%", "135%", "140%"}},
        {"skin_shading", "Graphics", "Skin shading",
            "The fighters' skin lit at every pixel instead of at the corners of their polygons, with a soft warm edge to "
            "its shadows and a gentle sheen. Off: as the Xbox draws it.", 0, {"Off", "Soft", "Medium", "Strong"}},
        {"contact_shadows", "Graphics", "Contact shadows",
            "The picture darkens softly where things are close together: under a chin or a strap, between an arm and the "
            "body, feet on the ground. Off: as the Xbox draws it.", 0, {"Off", "Soft", "Medium", "Strong"}},
        {"smooth_fighters", "Graphics", "Polygon smoothing",
            "The fighters' polygons divided and rounded as they are drawn, so limbs and outlines lose their corners. Medium: "
            "each as four. High: as sixteen. Only the picture changes.", 0, {"Off", "Medium", "High"}},
        {"fps_counter", "Graphics", "FPS counter",
            "The frames shown each second, in the top right corner. The game runs at 60.", 0, {}},
        {"frame_time_graph", "Graphics", "Frame time graph",
            "In the top right corner: how long this machine works on each frame, in milliseconds, as bars against the 16.7 "
            "the game gives one (the line): green with time to spare, yellow, then red where frames begin to drop. It is "
            "the time of the game's own thread on the processor: where the graphics chip or the drawing is what falls "
            "behind, the late frame is marked red over the line.", 0, {}},
        {"health_refill", "Training", "Health refills",
            "A fighter's health fills again once a combo is over (when it has stayed put for a moment).", 0, {}},
        {"infinite_time", "Training", "Infinite time", "The round's clock stays where it started.", 0, {}},
        {"input_display", "Training", "Input display",
            "What each fighter holds, newest at the top, down their side of the picture: for how many frames, the "
            "direction in numpad notation from their own side (6 towards the other fighter, 2 down), and the buttons "
            "(A horizontal, B vertical, K kick, G guard).",
            0, {}},
        {"combo_readout", "Training", "Combo readout",
            "Under each fighter's life bar: the hits and damage of their combo (a hit counts in it while the one hit "
            "is still reeling from the last), the last hit's damage, and the round's best. Health is 240 at full.",
            0, {}},
        {"hit_boxes", "Training", "Hit boxes",
            "The fighters' own collision shapes, as the game tests them: where each can be hit (blue circles), its "
            "pushing sphere (green), and the weapon and limbs that hit (lines: red while an attack is live).",
            0, {}},
        {"frame_data", "Training", "Frame data",
            "Under each fighter's life bar, its last move's startup (to its first live frame), active and recovery "
            "frames and the advantage after it on hit or guard; and a frame meter above the bottom of the picture, a "
            "cell a frame for each fighter: startup green, active red, recovery blue, stun yellow.",
            0, {}},
        {"dummy", "Training", "Dummy",
            "Record: your controls work player 2 (up to 20 seconds) while player 1 stands. Replay: player 2 does it "
            "again and again. In Practice (its dummy is player 2 while this is on) and VS Battle.",
            recomp::kFeatureSession, {"Off", "Record", "Replay"}},
        {"endless", "Modes", "Endless battle",
            "In any fight: the game plays both fighters, for as long as you like, with no knockouts, no clock and no "
            "bars. Touch a fighter's controls to take it over (for five seconds after you let go).",
            recomp::kFeatureSession, {}},
        {"no_damage_p1", "Cheats", "Player 1 takes no damage", "Player 1's health stays full.", 0, {}},
        {"no_damage_p2", "Cheats", "Player 2 takes no damage", "Player 2's health stays full.", 0, {}},
        {"one_hit", "Cheats", "One-hit knockouts", "Any hit empties the health of whoever it hits.", 0, {}},
        {"online_ping", "Online", "Ping",
            "During an online match, the time a packet takes to the other player and back, at the bottom of the picture "
            "(\"PING 42 ms\").",
            recomp::kFeatureEnhanced | recomp::kFeatureLauncher, {}},
        {"online_delay", "Online", "Input delay",
            "During an online match, how many frames each player's own controls are held back, at the bottom of the "
            "picture (\"DELAY 2\").",
            recomp::kFeatureLauncher, {}},
        {"online_hide_names", "Online", "Hide names",
            "During an online match, the two players' names (each gave theirs on the launcher's Online page) are at the "
            "bottom of the picture: this hides them.",
            recomp::kFeatureLauncher, {}},
    });
    return features;
}

int VoiceCharacter(const std::string &feature)
{
    for (const Voice &voice : kVoices)
        if (feature == voice.name) return voice.character;
    return -1;
}

const recomp::BindTable &BindingTable()
{
    static const struct Table {
        recomp::BindAction actions[kControlCount];
        recomp::BindTable table;
        Table()
        {
            for (int i = 0; i < kControlCount; ++i) {
                actions[i] = {kControls[i].name, kControls[i].title, {kControls[i].key, SDL_SCANCODE_UNKNOWN},
                    {kControls[i].pad, kControls[i].pad}};
            }
            table = {actions, kControlCount, kPlayers};
        }
    } table;
    return table.table;
}

std::string ShaderPreset(int choice, const std::string &settings_path)
{
    if (choice >= 1 && choice <= kPresetCount) {
        // (Android: the app unpacks its presets into a folder of its own and names it, GameActivity.java)
        if (const char *unpacked = std::getenv("SC2_SHADERS"); unpacked != nullptr && *unpacked)
            return std::string(unpacked) + "/" + kShaderPresets[choice - 1];
        const char *base = SDL_GetBasePath();
        return std::string(base != nullptr ? base : "") + "shaders/" + kShaderPresets[choice - 1];
    }
    if (choice != kPresetCount + 1 || settings_path.empty()) return {};
    // Your own: the first .slangp, by name, in shaders/ beside settings.ini
    std::vector<std::filesystem::path> found;
    std::error_code error;
    const std::filesystem::path folder = std::filesystem::path(settings_path).parent_path() / "shaders";
    for (const auto &entry : std::filesystem::directory_iterator(folder, error))
        if (entry.path().extension() == ".slangp") found.push_back(entry.path());
    std::sort(found.begin(), found.end());
    return found.empty() ? std::string() : found.front().string();
}

std::string ShaderKey(int choice, const std::string &settings_path)
{
    const std::string preset = ShaderPreset(choice, settings_path);
    if (preset.empty()) return {};
    const std::filesystem::path file = std::filesystem::u8path(preset);
    if (choice >= 1 && choice <= kPresetCount) return file.stem().u8string();
    return "own:" + file.filename().u8string();
}

float ChestMotion(int choice)
{
    static const float strengths[] = {1.0f, 0.25f, 0.5f, 2.0f, 3.0f, 4.0f};
    return choice >= 0 && choice < 6 ? strengths[choice] : 1.0f;
}

void SkinShading(int choice, float amounts[2])
{
    static const float to[][2] = {{0.0f, 0.0f}, {0.5f, 0.25f}, {0.75f, 0.5f}, {1.0f, 1.0f}};
    const int at = choice >= 0 && choice < 4 ? choice : 0;
    amounts[0] = to[at][0];
    amounts[1] = to[at][1];
}

float ContactShadows(int choice)
{
    return choice == 1 ? 0.4f : choice == 2 ? 0.65f : choice == 3 ? 0.9f : 0.0f;
}

float ChestSize(int choice)
{
    return choice >= 0 && choice < kChestSizes ? (70.0f + 5.0f * static_cast<float>(ChestSizePlace(choice))) / 100.0f : 1.0f;
}

Settings LoadSettings(const std::string &path)
{
    recomp::Ini ini(path);
    ini.load();
    const auto &features = Features();
    const std::vector<int> values = recomp::FeatureValues(ini, features);
    Settings settings;
    for (size_t i = 0; i < features.size(); ++i) {
        if (features[i].name == "health_refill") settings.health_refill = values[i] != 0;
        else if (features[i].name == "surround") settings.surround = values[i] != 0;
        else if (const int character = VoiceCharacter(features[i].name); character >= 0) settings.voices[character] = values[i];
        else if (features[i].name == "mono_sound") settings.mono_sound = values[i] != 0;
        else if (features[i].name == "fps_counter") settings.fps_counter = values[i] != 0;
        else if (features[i].name == "chest_motion") settings.chest_motion = values[i];
        else if (features[i].name == "chest_size") settings.chest_size = values[i];
        else if (features[i].name == "skin_shading") settings.skin_shading = values[i];
        else if (features[i].name == "contact_shadows") settings.contact_shadows = values[i];
        else if (features[i].name == "smooth_fighters") settings.smooth_fighters = values[i];
        else if (features[i].name == "frame_time_graph") settings.frame_time_graph = values[i] != 0;
        else if (features[i].name == "full_height") settings.full_height = values[i] != 0;
        else if (features[i].name == "hd_textures") settings.hd_textures = values[i] != 0;
        else if (features[i].name == "texture_dump") settings.texture_dump = values[i] != 0;
        else if (features[i].name == "infinite_time") settings.infinite_time = values[i] != 0;
        else if (features[i].name == "input_display") settings.input_display = values[i] != 0;
        else if (features[i].name == "combo_readout") settings.combo_readout = values[i] != 0;
        else if (features[i].name == "hit_boxes") settings.hit_boxes = values[i] != 0;
        else if (features[i].name == "frame_data") settings.frame_data = values[i] != 0;
        else if (features[i].name == "no_damage_p1") settings.no_damage[0] = values[i] != 0;
        else if (features[i].name == "no_damage_p2") settings.no_damage[1] = values[i] != 0;
        else if (features[i].name == "shader") settings.shader = values[i];
        else if (features[i].name == "renderer") settings.renderer = values[i] == 1 ? 1 : 0;
        else if (features[i].name == "language" && values[i] >= 0 && values[i] < 5) settings.language = values[i];
        else if (features[i].name == "one_hit") settings.one_hit = values[i] != 0;
        else if (features[i].name == "crt_output") settings.crt_output = std::clamp(values[i], 0, 2);
        else if (features[i].name == recomp::sdl::kBorderlessFeature) settings.borderless = values[i] == 1 ? 1 : 0;
        else if (features[i].name == "crt_display") settings.crt_display = std::clamp(values[i], 0, 4);
        else if (features[i].name == "online_ping") settings.online_ping = values[i] != 0;
        else if (features[i].name == "online_delay") settings.online_delay = values[i] != 0;
        else if (features[i].name == "online_hide_names") settings.online_hide_names = values[i] != 0;
        else if (features[i].name == "anisotropy" && values[i] >= 0 && values[i] <= 4)
            settings.anisotropy = values[i] == 0 ? 1u : 1u << values[i];
        else if (features[i].name == "anti_aliasing" && values[i] >= 0 && values[i] <= 4) {
            settings.msaa = values[i] >= 1 && values[i] <= 3 ? 1u << values[i] : 1u;
            settings.smaa = values[i] == 4;
        }
        else if (features[i].name == "resolution" && values[i] >= 0 && values[i] < static_cast<int>(kScaleChoices))
            settings.scale = kScales[values[i]];
    }
    return settings;
}

} // namespace sc2
