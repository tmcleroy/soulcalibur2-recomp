/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC2_HOOKS_H
#define SC2_HOOKS_H

#include "runtime.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Game hooks that wrap converted functions (sc2_hooks.c). */
RecompFunction recomp_sc2_hooks_lookup_manual(uint32_t address);

/* The movies' decoder (sc2_movie.c). */
RecompFunction sc2_movie_lookup(uint32_t address);

/* The scene the game last switched to (0x502A0: 5 title, 6 menus, 7 attract
   demo, 16 fight) and how many switches there have been, for scripted input
   timed from a scene's start (runner --input-scene). */
extern uint32_t sc2_scene;
extern uint32_t sc2_scene_switches;
/* How many times the fight has stepped (0x4A090): not while the game's own pause holds the fight */
extern uint32_t sc2_fight_steps;
/* A press asking the movie playing to end (sc2_menu.cpp), taken by the movie scene's update */
extern int sc2_movie_skip;
/* Fill the screen's height: the picture without the Xbox's bars (d3d8_adapter.c) */
extern bool sc2_full_height;
/* Chest movement: how far the fighters' chest joints swing, times the game's own (sc2_hooks.c) */
extern float sc2_chest_motion;
/* Chest size: how large they are, times their own (sc2_straps.c's sc2_chest_resize) */
extern float sc2_chest_size;
/* The skin shading's amounts, both 0 off (d3d_draw_shader.h) */
extern float recomp_d3d_skin[2];
extern float recomp_d3d_occlusion;   /* (the same file: contact shadows) */
/* Weapon Master's chapters and stages all open, from its map's next opening (on the map, at once: sc2_wm_unlock.c) */
void sc2_wm_unlock(void);

/* Online play: the host's seed for the game's random numbers, used in place of the clock the game seeds them from
   (sc2_netplay.h), when sc2_net_seeded. */
extern uint32_t sc2_net_seed;
extern int sc2_net_seeded;
/* Online, from the match's start: the reads of the controls so far, which the game's clock follows */
extern int sc2_net_live;
extern uint64_t sc2_net_reads;
extern uint64_t sc2_net_clock;

/* The free camera's freeze this frame (scene_freeze_adapter.c): none, the frame held, or one frame let through */
enum { SC2_FREEZE_NONE, SC2_FREEZE_HOLD, SC2_FREEZE_STEP };
int sc2_freeze_frame_action(void);
/* The start of each frame, where save states are taken and put back (sc2_frame.cpp); online, the runner's step
   there (rollback, runner.cpp netFrame) */
void sc2_frame_begins(void);
extern void (*sc2_net_frame)(void);
/* Frames not shown and not paced (d3d8_adapter.c): online, those played again after a rollback; offline, those
   above full speed */
extern int sc2_fast_forward;
/* An arcade monitor (sc2_crt.cpp), at each Swap at full speed (d3d8_adapter.c): the frame's picture made, before the
   Swap waits for its refresh; and handed to the presenter (the window put on the CRT at the first, the game's clock
   steered to the CRT's refreshes after, with the frame delay) */
void sc2_crt_arrived(void);
void sc2_crt_swapped(void);
/* The game's main thread (recomp_kernel_current_thread_id), the one whose frames those are: only its waits for the
   display are let through then */
extern uint32_t sc2_frame_thread;

/* The host's side of what the game's run depends on, kept with a save state (sc2_state.h): the reads online (the
   clocks follow them), the sound's random numbers and the fighters' voices (sc2_voices.h) */
typedef struct Sc2HostState {
    uint64_t net_reads;
    uint32_t own_rand;
    uint32_t voices;
} Sc2HostState;
void sc2_host_state_get(Sc2HostState *state);
/* Training's hit boxes, taken as the frame's 2D layer begins (sc2_training.cpp) */
void sc2_training_hit_boxes(void);
void sc2_host_state_set(const Sc2HostState *state);


#ifdef __cplusplus
}
#endif

#endif
