/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur II's settings, shared by the runner and the launcher: the
   features in settings.ini's [features] (recomp-common/settings.h) and the
   keys and buttons for each Xbox control ([keyboard1], [gamepad1], ...;
   recomp-common/launcher/src/bindings.h). */
#ifndef SC2_SETTINGS_H
#define SC2_SETTINGS_H

#include "../recomp-common/settings.h"
#include "../recomp-common/launcher/src/bindings.h"

#include <string>
#include <vector>

namespace sc2 {

/* Every feature, in the order the launcher shows them. */
const std::vector<recomp::FeatureInfo> &Features();

/* The Xbox controller's controls, each bindable to a key and a gamepad
   button or trigger, for two players. The sticks are not bindable: each
   player's gamepad drives them. */
const recomp::BindTable &BindingTable();

/* What settings.ini chooses, as the runner uses it. */
struct Settings {
    unsigned scale = 1;   /* internal resolution: N times 640x480 */
    unsigned anisotropy = 1;   /* the textures' anisotropic filtering, 1 off (RECOMP_D3D_ANISOTROPY) */
    unsigned msaa = 1;    /* anti-aliasing: MSAA's samples, 1 off (RECOMP_D3D_MSAA) ... */
    bool smaa = false;    /* ... or SMAA on the finished picture (RECOMP_D3D_SMAA) */
    int shader = 0;       /* the Shader feature's choice (ShaderPreset) */
    int language = 0;     /* English, Deutsch, Francais, Espanol, Italiano (XboxLanguage) */
    int renderer = 0;     /* Windows: 0 Vulkan, 1 Direct3D 11 (RECOMP_D3D_RENDERER) */
    int crt_output = 0;   /* the Arcade monitor page's: 0 off, 1 TV, 2 arcade monitor (sc2_crt.h) */
    int borderless = 0;   /* Full screen as: 0 full screen, 1 a borderless window (recomp-common's borderless.h) */
    int crt_display = 0;  /* ... and its CRT screen: 0 Auto, 1 the main one, 2-4 the others */
    bool health_refill = false;
    bool infinite_time = false;
    bool input_display = false, combo_readout = false, hit_boxes = false, frame_data = false;
    bool no_damage[2] = {false, false}, one_hit = false;   /* the cheats */
    bool fps_counter = false;
    bool frame_time_graph = false;
    bool surround = false;   /* the dashboard's surround with Dolby Digital (5.1): RECOMP_AUDIO_SURROUND */
    int chest_motion = 0;   /* (ChestMotion) */
    int chest_size = 0;     /* (ChestSize) */
    int skin_shading = 0;   /* (SkinShading) */
    int contact_shadows = 0;   /* (ContactShadows) */
    int smooth_fighters = 0;   /* (sc2_mesh.h) */
    int voices[33] = {};    /* (a character's, sc2_voices.h) */
    bool mono_sound = false; /* both sides of what is heard made one (audio_output.h) */
    bool full_height = false;   /* (d3d8_adapter.c, sc2_full_height) */
    bool hd_textures = false, texture_dump = false;   /* textures/ and textures-dump/ beside settings.ini */
    bool online_ping = true, online_delay = false, online_hide_names = false;   /* (sc2_online.h) */
};

Settings LoadSettings(const std::string &path);

/* The character of a Voices feature ("voice_taki"), or -1 */
int VoiceCharacter(const std::string &feature);

/* The Chest movement feature's choice as a multiple of the game's own swing (sc2_hooks.h, sc2_chest_motion). */
float ChestMotion(int choice);

/* The Skin shading feature's choice as the draw shader's two amounts (d3d_draw_shader.h, recomp_d3d_skin). */
void SkinShading(int choice, float amounts[2]);

/* The Contact shadows feature's choice as the presenter's strength (recomp_d3d_occlusion). */
float ContactShadows(int choice);

/* The Chest size feature's choice as a multiple of their own (sc2_chest_size): 0 is 1x, then 70% to 140% in steps of 5.
   The menu shows them in order, as a slider: a place there to a choice, and back. */
constexpr int kChestSizes = 15;
float ChestSize(int choice);
constexpr int ChestSizeAt(int place) { return place == 6 ? 0 : place < 6 ? place + 1 : place; }
constexpr int ChestSizePlace(int choice) { return choice <= 0 || choice >= kChestSizes ? 6 : choice <= 6 ? choice - 1 : choice; }

/* The Xbox's language code (XC_LANGUAGE) for the Language feature's choice: English 1, German 3, French 4,
   Spanish 5, Italian 6. */
constexpr int XboxLanguage(int choice) { return choice == 1 ? 3 : choice == 2 ? 4 : choice == 3 ? 5 : choice == 4 ? 6 : 1; }

/* The preset (a .slangp) for the Shader feature's choice, "" for Off (or Your own with none there): the game's
   shaders/ folder, or Your own's beside settings.ini. */
std::string ShaderPreset(int choice, const std::string &settings_path);

/* What the Shader settings page keeps a preset's values by in settings.ini ([shader settings: KEY]): the preset's name
   ("crt-lottes"), or "own:NAME.slangp" for Your own's; "" for Off. */
std::string ShaderKey(int choice, const std::string &settings_path);

/* Gives the runtime's host input the player's layout from settings.ini (the
   usual one where it says nothing) and which gamepad plays each port (its
   [controllers]: the launcher's Controllers page). The runner's alone
   (sc2_input.cpp). */
void ApplyBindings(const std::string &path);

/* Quit to launcher's key or button (the Controllers page's, bound to nothing until chosen) went down just now: true
   once per press, not for one held as the game started. `sampled` is the menu's own key sample
   (recomp_input_scancode_sample), nullptr in play. The caller quits as the menu's Quit game does. */
bool QuitPressed(const uint8_t *sampled);

/* The save-state keys and buttons the player chose (Controllers page), pressed now: recomp::kStateSave, kStateLoad,
   kStateSlotPrev and kStateSlotNext, each once per press (recomp-common's StatePresses). For play, the menu closed. */
unsigned StatePressed();

} // namespace sc2

#endif
