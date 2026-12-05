/* SPDX-License-Identifier: GPL-3.0-or-later */
/* An arcade monitor or TV of 15 kHz (recomp-common's arcade_screen.h, as cps2recomp has it): the launcher's Arcade
   monitor page (CRT output, CRT screen, sc2_settings.cpp) and everything that follows from them (sc2_crt.cpp). The
   Swap's two calls, sc2_crt_arrived and sc2_crt_swapped, are in sc2_hooks.h. */
#ifndef SC2_CRT_H
#define SC2_CRT_H

#include "../recomp-common/arcade_screen.h"

namespace sc2 {

/* The page's two settings, as the game starts (runner.cpp): CRT output 0 off, 1 TV, 2 arcade monitor; CRT screen 0
   Auto, 1 the main one, 2-4 the others */
void CrtChoose(int output, int screen);
/* The CRT output on (the picture then drawn at the Xbox's own 640x480: the runner leaves the resolution at 1x) */
bool CrtChosen();
/* The window full screen in the CRT's mode now (the menu compact) */
bool CrtShown();
/* The CRT picture's size and place (recomp-common's crt_picture.h, the menu's command, sc2_menu.cpp): what the mode
   has now, and the mode made again with another. Only where Switchres made the mode (SwitchresActive) */
recomp::sdl::CrtGeometry CrtGeometryNow();
void CrtSetGeometry(const recomp::sdl::CrtGeometry &geometry);
/* The Display page's Full screen as (recomp-common's borderless.h), as the game starts: 0 full screen, 1 a borderless
   window (never with the CRT output on: a CRT's mode always takes the screen over). True when the game is to start full
   screen as a borderless window (--fullscreen asked): the runner then keeps the presenter from starting it full screen
   SDL's way, and the window is covered at the first frame instead. */
bool BorderlessChoose(int choice);
/* Alt+Enter or F11 was pressed (an event filter's: the window is changed at the next frame, not in the filter) */
void FullScreenToggle();
/* The switch asked for made now (each frame of the game does it; the in-game menu, which stops the game, each of its own) */
void WindowUpdate();
/* The in-game menu (or the CRT picture) was up: its time not the game's (the steering and the frame delay start
   again) */
void CrtMenu();

} // namespace sc2

#endif
