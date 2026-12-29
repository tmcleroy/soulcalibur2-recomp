/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A suit's colours: its top and its bottom, each in a colour of the player's.

   A suit's model has a mark on each point of its cloth (alpha 0xFE: the suit maker's mark.py). As the suit is put in the
   game's file (sc2_suits.cpp) those points are told apart, top from bottom, by the low bits of their colour: 0xFED8D8D8
   with a number 0 to 15 in the low two bits of red and of green. The draw shader (d3d_draw_shader.cpp) knows them by it
   and colours what it reads of the cloth's texture by recomp_d3d_cloth[number]. So a change shows on the next frame, and
   nothing of the suit's own is changed. */
#ifndef SC2_CLOTH_H
#define SC2_CLOTH_H

#include <cstddef>
#include <cstdint>

namespace sc2 {

enum ClothPart { kTop, kBottom, kClothParts };
enum ClothMode { kOwnColours, kSolid, kShift, kClothModes };

struct ClothFacts {
    bool has[kClothParts] = {};     /* (a one-piece has a top alone) */
    float light[kClothParts] = {};  /* (how light the part's own texture is, 0 to 1) */
};
struct ClothColour {
    int mode = kOwnColours;
    int hue = 0, saturation = 80, value = 90; /* (degrees; percent) */
    bool operator==(const ClothColour &o) const
    { return mode == o.mode && hue == o.hue && saturation == o.saturation && value == o.value; }
};

constexpr int kClothPlaces = 8; /* (suits told apart at once: two numbers each) */

/* Tells the cloth's points apart, with numbers 2 * place and 2 * place + 1. False: not a model it can read (unchanged) */
bool TagCloth(uint8_t *model, size_t size, int place, ClothFacts &facts);
/* The colour as the shader takes it */
void ClothConstants(const ClothColour &colour, float light, float out[4]);
void HueToRgb(float hue, float saturation, float value, float rgb[3]);

} // namespace sc2
#endif
