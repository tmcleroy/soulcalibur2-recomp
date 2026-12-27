/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The player's key and button layout (sc2_settings.cpp's table, as
   settings.ini chooses it) and which gamepad is which player's (the
   launcher's Controllers page: [controllers]) given to the runtime's host
   input. */
#include "sc2_settings.h"

#include "../recomp-common/gamepads.h"
#include "input_host_win32.h"
#include "input_keyboard_win32.h"

#include <cstdio>
#include <cstring>

namespace sc2 {

namespace {

recomp::Bindings g_bindings;                                   // (settings.ini's, as ApplyBindings read them)
SDL_Gamepad *g_players[recomp::kBindMaxPlayers] = {};          // (each player's own gamepad, AssignPads')

recomp::PadChoices &PadChoices()
{
    static recomp::PadChoices choices;
    return choices;
}

/* (the host input's RecompInputHostAssign: called when a gamepad comes or
   goes) Those chosen for a player play that player's port, the rest the
   ports left in the order they were connected, so with nothing chosen each
   gamepad plays the port of its seat, as before; one chosen as nobody's
   plays nothing. */
void AssignPads(SDL_Gamepad *const *seats, uint32_t count, SDL_Gamepad **ports)
{
    SDL_Gamepad *players[recomp::kBindMaxPlayers] = {};
    const int seatCount = static_cast<int>(count);
    const int portCount = static_cast<int>(RECOMP_INPUT_PORT_COUNT) < recomp::kBindMaxPlayers
        ? static_cast<int>(RECOMP_INPUT_PORT_COUNT) : recomp::kBindMaxPlayers;
    for (int seat = 0; seat < seatCount; ++seat) {
        if (seats[seat] == nullptr) continue;
        const std::string identity = recomp::PadIdentity(SDL_GetGamepadID(seats[seat]));
        std::fprintf(stderr, "sc2 input: gamepad in seat %d is %s, chosen %s\n", seat, identity.c_str(),
            recomp::PadChoiceText(PadChoices().of(identity)).c_str());
    }
    recomp::AssignPads(PadChoices(), seats, seatCount, portCount, players);
    for (int port = 0; port < portCount; ++port) ports[port] = players[port];
    std::memcpy(g_players, players, sizeof g_players);
}

} // namespace

void ApplyBindings(const std::string &path)
{
    static const struct { const char *name; RecompInputControl control; } kControls[] = {
        {"up", RECOMP_INPUT_CONTROL_UP}, {"down", RECOMP_INPUT_CONTROL_DOWN},
        {"left", RECOMP_INPUT_CONTROL_LEFT}, {"right", RECOMP_INPUT_CONTROL_RIGHT},
        {"start", RECOMP_INPUT_CONTROL_START}, {"back", RECOMP_INPUT_CONTROL_BACK},
        {"a", RECOMP_INPUT_CONTROL_A}, {"b", RECOMP_INPUT_CONTROL_B},
        {"x", RECOMP_INPUT_CONTROL_X}, {"y", RECOMP_INPUT_CONTROL_Y},
        {"black", RECOMP_INPUT_CONTROL_BLACK}, {"white", RECOMP_INPUT_CONTROL_WHITE},
        {"ltrigger", RECOMP_INPUT_CONTROL_LEFT_TRIGGER}, {"rtrigger", RECOMP_INPUT_CONTROL_RIGHT_TRIGGER},
    };
    const recomp::BindTable &table = BindingTable();
    const recomp::Bindings bindings = recomp::LoadBindings(path, table);
    g_bindings = bindings;
    RecompInputHostLayout layout;
    for (uint32_t port = 0; port < RECOMP_INPUT_PORT_COUNT; ++port) {
        for (uint32_t control = 0; control < RECOMP_INPUT_CONTROL_COUNT; ++control)
            layout.controls[port][control] = {-1, -1, -1};
    }
    for (int action = 0; action < table.count; ++action) {
        for (const auto &entry : kControls) {
            if (std::strcmp(entry.name, table.actions[action].name) != 0) continue;
            for (int player = 0; player < table.players; ++player) {
                RecompInputHostBinding &binding = layout.controls[player][entry.control];
                const SDL_Scancode key = bindings.key[player][action];
                binding.scancode = key != SDL_SCANCODE_UNKNOWN ? static_cast<int16_t>(key) : -1;
                binding.pad_button = static_cast<int16_t>(bindings.pad[player][action].button);
                binding.pad_axis = static_cast<int16_t>(bindings.pad[player][action].axis);
            }
        }
    }
    static_assert(recomp::StickInput(SDL_GAMEPAD_AXIS_RIGHTY, true) == RECOMP_INPUT_STICK_WAY(SDL_GAMEPAD_AXIS_RIGHTY, 1),
        "a stick's way is the same number in the bindings and in the runtime");
    recomp_input_host_set_layout(&layout);
    /* A controller's layout set in the launcher (Controllers, Set up buttons): the last folder with one. The runtime
       starts SDL's gamepads later, on the thread that polls them, and SDL reads the file this names then. */
    for (const std::filesystem::path &folder : recomp::GamepadMappingFolders(path)) {
        std::error_code error;
        const std::filesystem::path file = folder / recomp::kGamepadMappingsFile;
        if (folder.empty() || !std::filesystem::is_regular_file(file, error)) continue;
        const auto name = file.u8string();
        SDL_SetHint(SDL_HINT_GAMECONTROLLERCONFIG_FILE, std::string(name.begin(), name.end()).c_str());
    }
    PadChoices() = recomp::LoadPadChoices(path);
    recomp_input_host_set_assign(AssignPads);
}

bool QuitPressed(const uint8_t *sampled)
{
    static recomp::QuitPress press;
    const recomp::BindTable &table = BindingTable();
    bool keys[RECOMP_INPUT_SCANCODE_COUNT] = {};
    const int action = recomp::QuitActionOf(table);
    if (action >= 0) {
        for (int player = 0; player < table.players && player < recomp::kBindMaxPlayers; ++player) {
            const SDL_Scancode key = g_bindings.key[player][action];
            if (key == SDL_SCANCODE_UNKNOWN || key >= RECOMP_INPUT_SCANCODE_COUNT) continue;
            keys[key] = sampled ? sampled[key] != 0u : recomp_input_scancode_held(key);
        }
    }
    return press.Step(recomp::QuitHeld(g_bindings, table, keys, RECOMP_INPUT_SCANCODE_COUNT, g_players));
}

unsigned StatePressed()
{
    static recomp::StatePresses presses;
    const recomp::BindTable &table = BindingTable();
    bool keys[RECOMP_INPUT_SCANCODE_COUNT] = {};
    for (const recomp::BindAction &state : recomp::kStateActions) {
        const int action = recomp::ActionNamed(table, state.name);
        if (action < 0) continue;
        for (int player = 0; player < table.players && player < recomp::kBindMaxPlayers; ++player) {
            const SDL_Scancode key = g_bindings.key[player][action];
            if (key == SDL_SCANCODE_UNKNOWN || key >= RECOMP_INPUT_SCANCODE_COUNT) continue;
            if (recomp_input_scancode_held(key)) keys[key] = true;
        }
    }
    return presses.Step(g_bindings, table, keys, RECOMP_INPUT_SCANCODE_COUNT, g_players);
}

} // namespace sc2
