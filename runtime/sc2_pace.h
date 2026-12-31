// SPDX-License-Identifier: GPL-3.0-or-later
// Online play's timing, apart from the socket and the game so it can be tested (tools/test_pace.cpp): how many frames
// a player's controls wait for the connection there is, and which of the two games is ahead and by how much. The ideas
// and the numbers follow Shizzo2U's recomp-runtime/netplay.c (NoRain211, GPL-3.0).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sc2 {

constexpr int kMostNetDelay = 12;
constexpr double kNetFrameMs = 1000.0 / 60.0;

// The round trips last measured: the middle one is the ping, and the jitter how much longer the slowest tenth took. A
// game that stood still a moment (loading) gives a few long ones, which move neither.
class PingMeter {
public:
    void Add(double ms) { kept[count++ % kKept] = ms; }
    unsigned Count() const { return count; }
    double Ping() const { return At(0.5); }
    double Jitter() const { return At(0.9) - At(0.5); }

private:
    static constexpr unsigned kKept = 64;
    double At(double share) const
    {
        const unsigned size = std::min(count, kKept);
        if (!size) return 0.0;
        std::array<double, kKept> sorted = kept;
        std::sort(sorted.begin(), sorted.begin() + size);
        return sorted[static_cast<unsigned>(share * (size - 1))];
    }
    std::array<double, kKept> kept{};
    unsigned count = 0;
};

// The frames the other side's controls are behind: half the round trip and its jitter (two frames of that at most: a
// bad moment must not slow a whole round), rounded up, and the frame they wait to be sent
inline int FramesBehind(double ping, double jitter)
{
    const double way = (std::max(0.0, ping) + std::clamp(jitter, 0.0, 66.0)) / 2.0;
    return static_cast<int>(std::ceil(way / kNetFrameMs - 1e-6)) + 1;
}

// Where every frame waits for the other side's controls (the menus, loading, delay-based fights): none is waited for
inline int WaitingDelay(double ping, double jitter) { return std::min(FramesBehind(ping, jitter), kMostNetDelay); }

// In a fight with rollback: two frames of it are left to guessing, two at least and eight at most are waited
inline int RollbackDelay(double ping, double jitter) { return std::clamp(FramesBehind(ping, jitter) - 2, 2, 8); }

// Which game is ahead. Each side's lead is its frame less the other's as last heard; both have the same trip in them, so
// half their difference is how far one really is ahead. That one's frames are then each made a 16th longer until it is
// not, too little to be seen.
class FrameSync {
public:
    // At each new frame, this side's lead: how much longer this frame is to be, in frames (0 to 1/16)
    double Step(int lead)
    {
        ours[oursCount++ % kKept] = lead;
        if (owed <= 0.0 && resting == 0 && oursCount >= kKept && theirsCount >= kKept) {
            double difference = 0.0;
            for (int n = 0; n < kKept; n++) difference += ours[n] - theirs[n];
            const double ahead = difference / (2.0 * kKept);
            if (ahead >= 0.25) {
                owed = std::min(ahead, 8.0);
                resting = kKept * 2; // (the leads kept are from before it: new ones first)
            }
        }
        if (owed > 0.0) {
            const double step = std::min(owed, 1.0 / 16.0);
            owed -= step;
            if (owed < 1e-9) owed = 0.0;
            return step;
        }
        if (resting > 0) resting--;
        return 0.0;
    }
    // The other side's lead, once for each new frame of theirs
    void Heard(int lead) { theirs[theirsCount++ % kKept] = lead; }

private:
    static constexpr int kKept = 16;
    std::array<int, kKept> ours{}, theirs{};
    unsigned oursCount = 0, theirsCount = 0;
    int resting = 0;
    double owed = 0.0;
};

} // namespace sc2
