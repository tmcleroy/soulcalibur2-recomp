// SPDX-License-Identifier: GPL-3.0-or-later
// Tests runtime/sc2_pace.h: c++ -std=c++17 -Iruntime tools/test_pace.cpp -o /tmp/test_pace && /tmp/test_pace
#include "sc2_pace.h"

#include <cstdio>
#include <deque>

static int failed;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); failed = 1; } } while (0)

int main()
{
    using namespace sc2;
    CHECK(WaitingDelay(0, 0) == 1);
    CHECK(WaitingDelay(100, 0) == 4);
    CHECK(WaitingDelay(200, 0) == 7);
    CHECK(WaitingDelay(300, 0) == 10);
    CHECK(WaitingDelay(2000, 0) == kMostNetDelay);
    CHECK(WaitingDelay(100, 1000) == WaitingDelay(166, 0)); // (jitter: two frames at most)
    CHECK(RollbackDelay(0, 0) == 2);
    CHECK(RollbackDelay(100, 0) == 2);
    CHECK(RollbackDelay(200, 0) == 5);
    CHECK(RollbackDelay(1000, 0) == 8);
    PingMeter meter;
    for (int n = 0; n < 60; n++) meter.Add(n % 2 ? 98 : 102);
    for (int n = 0; n < 4; n++) meter.Add(600); // (a loading stall)
    CHECK(meter.Ping() <= 102 && meter.Jitter() <= 4);
    // Two games, one starting `begun` frames after the other, `trip` frames each way (not the same both ways): they
    // end beside each other, and the one behind is never slowed
    for (const double begun : {0.0, 0.6, 3.0, 6.0}) {
        for (const double back : {2.0, 5.0}) {
            FrameSync sync[2];
            struct Said { double due; int frame, lead; };
            std::deque<Said> way[2];
            double at[2] = {0.0, begun}, slowed[2] = {};
            int frame[2] = {}, heard[2] = {};
            const double trip[2] = {2.0, back};
            for (int n = 0; n < 4000; n++) {
                const int who = at[0] <= at[1] ? 0 : 1;
                const double now = at[who];
                for (auto &in = way[1 - who]; !in.empty() && in.front().due <= now; in.pop_front()) {
                    heard[who] = in.front().frame;
                    sync[who].Heard(in.front().lead);
                }
                const int lead = heard[who] ? frame[who] - heard[who] : 0;
                const double longer = heard[who] ? sync[who].Step(lead) : 0.0;
                slowed[who] += longer;
                way[who].push_back({now + trip[who], frame[who], lead});
                frame[who]++;
                at[who] += 1.0 + longer;
            }
            // (how far apart the same frame is on the two, by the clock)
            const double apart = (at[1] - frame[1]) - (at[0] - frame[0]);
            const double fair = (trip[1] - trip[0]) / 2.0; // (what equal leads come to when the two ways differ)
            if (std::abs(std::abs(apart) - std::abs(fair)) > 1.0) {
                std::printf("begun %.1f back %.1f: apart %.2f slowed %.2f %.2f\n", begun, back, apart, slowed[0], slowed[1]);
                failed = 1;
            }
        }
    }
    std::puts(failed ? "test_pace: FAILED" : "test_pace: ok");
    return failed;
}
