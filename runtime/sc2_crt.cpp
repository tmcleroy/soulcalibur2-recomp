/* SPDX-License-Identifier: GPL-3.0-or-later */
/* An arcade monitor or TV of 15 kHz, as cps2recomp has it (recomp-common's arcade_screen.h; its docs/PICTURE.md,
   "Arcade monitor"): two settings on the launcher's Arcade monitor page, CRT output and CRT screen, and the rest
   following from them.

   The Xbox's picture: 640 x 480, interlaced, at 59.94 Hz (NTSC; the European disc runs here at 60 Hz too, as with the
   Xbox's PAL60). On a CRT of 15 kHz that is 640 x 480i: Switchres (Windows; Linux on X11) makes it at exactly 59.94 Hz within the
   ranges of a TV (generic_15) or an arcade monitor (arcade_15), else a 640 x 480 mode the system lists near that rate,
   else the CRT's desktop as it is. Its own 640 columns, not a super resolution: the Xbox's own pixels, which a card
   makes as they are (a super resolution is for a board's few columns, 384, that no card can make evenly), and the
   presenter keeps the picture's shape in the window, which on a mode of 640 x 480 is the whole screen. Interlaced,
   not 240 lines: the game draws 480 lines (its menus' letters, its 3D) and the Xbox sent them to a TV as 480i; 240
   would throw half of them away. The picture is drawn at that 640 x 480 (the Resolution feature left at 1x).

   In that mode the game is synced to the screen (offline, at full speed): where the system says when the screen
   refreshes (Windows: recomp-common's RefreshClock), the game's frame clock (d3d_vblank.cpp, 60 Hz of its own) is
   steered (recomp_d3d_vblank_nudge) so each frame's picture is handed over just before the refresh that shows it, at
   the screen's rate (59.94: the Xbox's own speed), one frame a refresh; and each frame's start waits (the frame
   delay, as ArcadeScreen's) until as late before that as its recent work and a margin allow, so its controls are
   read later. Elsewhere: on macOS the display phase (d3d_display_phase.cpp, which follows a 59.94 Hz screen as it
   does 60 and 120) keeps the frames on the screen's refreshes; on Linux the clock follows the mode's listed rate.
   Online, always the game's own clock. The in-game menu is compact on it. */
#include "sc2_crt.h"

#include "../recomp-common/borderless.h"
#include "sc2_menu.h"
#include "sc2_online.h"

extern "C" {
#include "d3d_vblank.h"
#include "sc2_hooks.h"
#include "xapi_time_adapter.h"
void recomp_kernel_wait_for_vblank(uint64_t deadline_ns);
}

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

/* The Xbox's picture as a CRT shows it (NTSC's 60000/1001 Hz fields) */
const recomp::sdl::ArcadeBoard kXbox{640, 480, 60000.0 / 1001.0, true};
/* The runtime's own frame (d3d_vblank.cpp's interval) */
constexpr double kGameFrameNs = 1e9 / 60.0;
/* How long before the refresh the picture is handed over: the presenter's drawing of it and its flip */
constexpr double kHandNs = 2e6;
constexpr double kLeastMargin = 1.5e6, kMostMargin = 6e6;

int output = 0, screen_choice = 0;

/* The Full screen as choice (1: a borderless window), the window's switch to it and back (recomp-common's borderless.h),
   and what is asked of it: the start full screen (the launcher's Full screen) and the keys' switches, both done at
   the next frame (WindowFrame) */
int borderless_choice = 0;
recomp::sdl::BorderlessWindow borderless;
std::atomic<bool> toggle_asked{false};
bool start_full = false, window_seen = false;

bool BorderlessWanted() { return borderless_choice == 1 && output == 0; }

/* The game's window (the presenter made it), or null before it has one */
SDL_Window *GameWindow()
{
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    SDL_Window *found = windows != nullptr && count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    return found;
}

/* Each frame: the start full screen and the keys' switches done, the way the Full screen as choice says (everything that
   asks if the window is full screen asks the BorderlessWindow: a borderless window has no full screen flag) */
void WindowFrame()
{
    SDL_Window *game = GameWindow();
    if (game == nullptr || (SDL_GetWindowFlags(game) & SDL_WINDOW_HIDDEN)) return;
    const bool borderlessNow = BorderlessWanted();
    if (!window_seen) {
        window_seen = true;
        /* (a start full screen the presenter made as SDL's own, with Steam's, becomes the borderless one) */
        if (start_full || (borderlessNow && (SDL_GetWindowFlags(game) & SDL_WINDOW_FULLSCREEN)))
            borderless.Go(game, true, borderlessNow, recomp::sdl::BorderlessWindow::DisplayOf(game));
    }
    if (toggle_asked.exchange(false))
        borderless.Go(game, !borderless.IsFullScreen(game), borderlessNow, recomp::sdl::BorderlessWindow::DisplayOf(game));
}

recomp::sdl::ArcadeScreen &Arcade()
{
    static recomp::sdl::ArcadeScreen screen(kXbox);
    return screen;
}

recomp::sdl::ArcadeChoices Choices()
{
    recomp::sdl::ArcadeChoices choices;
    choices.mode = output ? recomp::sdl::ArcadeMode::Board : recomp::sdl::ArcadeMode::Off;
    choices.screen = recomp::sdl::CrtScreen(screen_choice, output);
    choices.switchres = recomp::sdl::SwitchresBuilt() && output != 0;
    choices.monitor = recomp::sdl::CrtMonitorPreset(output);
    choices.boardPace = false;
    return choices;
}

SDL_Window *window;

/* The window to the CRT, full screen in its mode, at the first Swap (the presenter made it) */
void Place()
{
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    window = windows != nullptr && count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    if (window == nullptr) return;
    const bool hidden = (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0;
    const recomp::sdl::ArcadeChoices choices = Choices();
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) {
        SDL_SetWindowFullscreen(window, false);
        SDL_SyncWindow(window);
    }
    recomp::sdl::CentreOnScreen(window, choices.screen);
    Arcade().SetFullscreen(window, choices, !hidden);
    if (!hidden) SDL_SetWindowFullscreen(window, true); /* (always, even with full screen off: a window there would be larger than its lines) */
    SDL_SyncWindow(window);
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    const char *name = SDL_GetDisplayName(SDL_GetDisplayForWindow(window));
    std::fprintf(stderr, "recomp sc2: crt output %s on %s (CRT screen %s): window %dx%d%s, the screen %dx%d at %.3f Hz%s\n",
        recomp::sdl::kCrtOutputNames[output], name ? name : "?", recomp::sdl::kCrtScreenNames[screen_choice], width, height,
        hidden ? " (hidden: not made full screen)" : "", mode ? mode->w : 0, mode ? mode->h : 0, mode ? mode->refresh_rate : 0.0f,
        Arcade().OnArcade(window) ? ": in the CRT's mode" : ": not in a mode of the CRT's (the picture as on any screen)");
}

/* The steering of the game's frame clock to the screen, and the frame delay */
recomp::sdl::RefreshClock refreshes;
bool clock_on = false;
int clock_width = 0, clock_height = 0;
SDL_DisplayID clock_display = 0;
struct Steering {
    uint64_t arrived = 0; /* this frame's picture made (sc2_crt_arrived) */
    uint64_t resumed = 0; /* its work's start: the last frame's delay over */
    uint64_t aimed = 0;   /* when this frame's picture was to be handed over, by the last frame's reckoning */
    bool locked = false;
    double work = 0, margin = kLeastMargin;
    int missed = 0, calm = 0;
    /* (the log's, every 600 frames) */
    uint64_t since = 0;
    int frames = 0;
    double delays = 0, errors = 0;
};
Steering steering;
bool said_unfollowed = false;
double listed_period = 0; /* (no refreshes known: the mode's listed rate's, followed) */

void Reset()
{
    const double work = steering.work, margin = steering.margin;
    steering = Steering{};
    steering.work = work * 0.5;
    steering.margin = margin;
}

bool Synced()
{
    return window != nullptr && Arcade().OnArcade(window) && !sc2::OnlineInMatch() && sc2_net_frame == nullptr &&
        sc2::GameSpeed() == 1.0 && !sc2_fast_forward;
}

/* The game's clock to the screen's refreshes, with the frame delay; just after a picture was handed over */
void Steer()
{
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if (!clock_on || width != clock_width || height != clock_height || display != clock_display) {
        refreshes.Start(window); /* (Windows; elsewhere it never says) */
        clock_on = true;
        clock_width = width;
        clock_height = height;
        clock_display = display;
        listed_period = 0;
        if (const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(display);
            mode != nullptr && std::fabs(mode->refresh_rate - kXbox.rate) < recomp::sdl::kArcadeRateRoom) {
            listed_period = mode->refresh_rate_numerator > 0
                ? 1e9 * mode->refresh_rate_denominator / mode->refresh_rate_numerator : 1e9 / mode->refresh_rate;
        }
        Reset();
    }
    const uint64_t now = SDL_GetTicksNS();
    uint64_t refresh = 0;
    double period = 0;
    if (!refreshes.Next(now, refresh, period)) {
#if !defined(__APPLE__)
        /* (the refreshes not known, Linux: the clock at the mode's rate as the system lists it, each frame one of them) */
        if (listed_period > 0) recomp_d3d_vblank_nudge(std::llround(listed_period - kGameFrameNs));
#endif
        if (!said_unfollowed) {
            said_unfollowed = true;
#if defined(__APPLE__)
            std::fprintf(stderr, "recomp sc2: crt: the screen's refreshes followed by the display phase (macOS), no frame delay\n");
#else
            std::fprintf(stderr, "recomp sc2: crt: the screen's refreshes not known: the game's clock at the mode's %.3f Hz, no frame delay\n",
                listed_period > 0 ? 1e9 / listed_period : 0.0);
#endif
        }
        steering.resumed = 0;
        return;
    }
    /* The picture just handed over goes up at `refresh`, the first after now: it was to be handed kHandNs before it.
       The clock moved by the difference (a fifth of it a frame once locked, the first time all of it), and by the
       screen's refresh against the game's own each frame */
    double error = static_cast<double>(refresh) - kHandNs - static_cast<double>(now);
    if (error > period / 2) error -= period; /* (just after a refresh: it was late for that one, not early for the next) */
    const double step = steering.locked ? std::clamp(error * 0.2, -1e6, 1e6) : error;
    steering.locked = true;
    recomp_d3d_vblank_nudge(std::llround(period - kGameFrameNs + step));
    /* The frame delay: this frame's work (from its start to its picture made, never the wait for the refresh) the
       longest of late, decaying; a refresh missed (the picture made after it was to be handed over) widens the
       margin, a long while with none narrows it again */
    if (steering.resumed && steering.arrived > steering.resumed) {
        const double work = std::min(static_cast<double>(steering.arrived - steering.resumed), period);
        steering.work = std::max(work, steering.work * 0.98);
    }
    if (steering.aimed && steering.arrived > steering.aimed) {
        ++steering.missed;
        steering.margin = std::min(steering.margin + 0.5e6, kMostMargin);
        steering.calm = 0;
    } else if (steering.aimed && ++steering.calm >= 600 && steering.margin > kLeastMargin) {
        steering.margin = std::max(steering.margin - 0.25e6, kLeastMargin);
        steering.calm = 0;
    }
    /* (the next frame handed over at the clock's next refresh, a period on as moved: it starts as late before that as
       its work and the margin allow, the time meanwhile the other threads', the sound's) */
    const double next = static_cast<double>(now) + period + step;
    steering.aimed = static_cast<uint64_t>(next);
    double delay = 0;
    static const bool no_delay = [] {
        const char *value = std::getenv("RECOMP_FRAME_DELAY");
        return value != nullptr && std::strcmp(value, "0") == 0;
    }();
    if (!no_delay && steering.work > 0 && steering.work + steering.margin < period * 0.9) {
        delay = std::clamp(next - steering.work - steering.margin - static_cast<double>(now), 0.0, period);
        if (delay > 2e5) {
            const uint64_t guest = recomp_xapi_performance_counter();
            recomp_kernel_wait_for_vblank(guest + static_cast<uint64_t>(delay));
            const uint64_t until = now + static_cast<uint64_t>(delay), after = SDL_GetTicksNS();
            if (after < until) SDL_DelayPrecise(until - after);
        }
    }
    steering.resumed = SDL_GetTicksNS();
    /* (in the log every 600 frames: the screen's rate measured, the frames a second, the delay) */
    steering.delays += delay;
    steering.errors += std::fabs(error);
    if (!steering.since) {
        steering.since = steering.resumed;
        steering.frames = 0;
        steering.delays = steering.errors = 0;
    } else if (++steering.frames == 600) {
        std::fprintf(stderr, "recomp sc2: crt: synced to the screen at %.3f Hz, %.3f frames a second, frame delay %.1f ms "
            "(work %.1f ms, margin %.1f ms), %d refreshes missed, handed %.2f ms off on average\n", 1e9 / period,
            steering.frames * 1e9 / static_cast<double>(steering.resumed - steering.since), steering.delays / steering.frames / 1e6,
            steering.work / 1e6, steering.margin / 1e6, steering.missed, steering.errors / steering.frames / 1e6);
        steering.since = steering.resumed;
        steering.frames = 0;
        steering.delays = steering.errors = 0;
        steering.missed = 0;
    }
}

} // namespace

namespace sc2 {

void CrtChoose(int crt_output, int crt_screen)
{
    output = std::clamp(crt_output, 0, 2);
    screen_choice = std::clamp(crt_screen, 0, 4);
#ifdef __ANDROID__
    output = 0; /* (no CRT on a phone) */
#endif
    if (output == 0) return;
    std::atexit([] { Arcade().Close(); }); /* (the desktop's mode as it was, Switchres's taken out) */
    std::fprintf(stderr, "recomp sc2: crt output %s (%s), screen %s: 640x480 interlaced at %.3f Hz%s\n",
        recomp::sdl::kCrtOutputNames[output], recomp::sdl::kMonitorPresets[recomp::sdl::CrtMonitorPreset(output)],
        recomp::sdl::kCrtScreenNames[screen_choice], kXbox.rate,
        recomp::sdl::SwitchresBuilt() ? ", made by Switchres" : " (no Switchres here: a mode the system lists)");
}

bool CrtChosen() { return output != 0; }

bool BorderlessChoose(int choice)
{
#ifdef __ANDROID__
    choice = 0; /* (no window to change on a phone) */
#endif
    borderless_choice = choice == 1 ? 1 : 0;
    const char *full = std::getenv("RECOMP_D3D_FULLSCREEN");
    start_full = BorderlessWanted() && full != nullptr && full[0] != '\0' && std::strcmp(full, "0") != 0;
    return start_full;
}

void FullScreenToggle() { toggle_asked = true; }

void WindowUpdate() { WindowFrame(); }

bool CrtShown() { return output != 0 && window != nullptr && Arcade().OnArcade(window); }

recomp::sdl::CrtGeometry CrtGeometryNow() { return Arcade().Geometry(); }

void CrtSetGeometry(const recomp::sdl::CrtGeometry &geometry) { Arcade().SetGeometry(geometry); }

void CrtMenu()
{
    Reset();
    Arcade().Menu();
}

} // namespace sc2

extern "C" void sc2_crt_arrived(void)
{
    if (output != 0) steering.arrived = SDL_GetTicksNS();
}

extern "C" void sc2_crt_swapped(void)
{
    WindowFrame();
    if (output == 0) return;
    if (window == nullptr) {
        Place();
        return;
    }
    if (!Synced()) {
        Reset();
        return;
    }
    Steer();
}
