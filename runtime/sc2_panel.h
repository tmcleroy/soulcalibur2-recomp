/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Soulcalibur II's panels over the game, beside the runtime's overlay text (overlay_text.h): training's input display
   and combo readout, one of each on each player's side, its hit boxes and frame meter, and a note for a few
   seconds. Filled once a frame on the
   game's side (sc2_training.cpp) and drawn by the overlay (overlay_imgui_panel.cpp), possibly on another thread. */
#ifndef SC2_PANEL_H
#define SC2_PANEL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SC2_PANEL_INPUT_ROWS = 12,
    SC2_PANEL_READOUT_ROWS = 7,
    SC2_PANEL_TEXT = 48,
    SC2_PANEL_SHAPES = 64,
    SC2_PANEL_METER = 80,
    SC2_PANEL_FRAME_TIME_WIDTH = 64,
    SC2_PANEL_FRAME_TIME_HEIGHT = 31,
};

/* A frame meter's cell: what a fighter did that frame */
enum { SC2_METER_NONE, SC2_METER_FREE, SC2_METER_STARTUP, SC2_METER_ACTIVE, SC2_METER_RECOVERY, SC2_METER_STUN };

/* A hit box as the picture shows it, in the game's 640x480 frame: a circle (a sphere: where a fighter can be hit,
   or its pushing sphere) or a line (a capsule: a weapon or a limb, which hits) */
enum { SC2_SHAPE_HURT, SC2_SHAPE_PUSH, SC2_SHAPE_ATTACK, SC2_SHAPE_ATTACK_LIVE };
typedef struct Sc2PanelShape {
    float x0, y0, x1, y1, radius;
    unsigned kind;
} Sc2PanelShape;

typedef struct Sc2Panel {
    /* Each player's (player 1 left, player 2 right): the input display, newest first, and the readout */
    unsigned input_rows[2];
    char input[2][SC2_PANEL_INPUT_ROWS][SC2_PANEL_TEXT];
    unsigned readout_rows[2];
    char readout[2][SC2_PANEL_READOUT_ROWS][SC2_PANEL_TEXT];
    char note[96];
    /* The FPS counter (top right), "" when off */
    char fps[16];
    /* The Frame time graph (top right, under it): recomp-common's small one as it draws it, red in the low byte */
    bool frame_time_shown;
    uint32_t frame_time[SC2_PANEL_FRAME_TIME_WIDTH * SC2_PANEL_FRAME_TIME_HEIGHT];
    unsigned shape_count;
    Sc2PanelShape shapes[SC2_PANEL_SHAPES];
    /* The frame meter: a row for each fighter, oldest cell first */
    /* Character select's suits (sc2_suits.h), for each side: its rows, the one worn, those that are favourites; and the
       line that says which button opens them */
    unsigned suit_rows[2], suit_at[2], suit_marks[2];
    char suit_title[2][SC2_PANEL_TEXT], suit[2][13][SC2_PANEL_TEXT], suit_foot[2][SC2_PANEL_TEXT];
    unsigned suit_edge[2]; /* (nonzero: at the screen's side) */
    char suit_hint[96];
    /* The suit's colours (Y there) in place of the list: a colour wheel under the rows, the spot chosen on it (each -1 to
       1, up), how light, and what it comes to (0xAABBGGRR) */
    bool wheel[2];
    float wheel_x[2], wheel_y[2], wheel_light[2];
    unsigned wheel_color[2];
    unsigned meter_length;
    unsigned char meter[2][SC2_PANEL_METER];
} Sc2Panel;

/* The frame's work, for the Frame time graph (sc2_training.cpp): Swap's thread says when a frame is done (`counted`: one
   shown, at the game's pace), before the wait for its turn, and when it goes on to the next; and what it sleeps in
   between, waiting for the display (began, ended) */
void sc2_frame_work_done(bool counted);
void sc2_frame_work_next(void);
void sc2_frame_work_wait(bool ended);

void sc2_panel_publish(const Sc2Panel *panel);
void sc2_panel_take(Sc2Panel *panel);
bool sc2_panel_empty(const Sc2Panel *panel);

#ifdef __cplusplus
}
#endif

#endif
