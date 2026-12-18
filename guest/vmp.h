/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PlayStation 2 models rewritten as Xbox models (VMX): the port of
   tools/guests/vmp.py and vmp2vmx.py, which describe the formats. */
#ifndef SC2_GUEST_VMP_H
#define SC2_GUEST_VMP_H

#include "bytes.h"
#include <array>

namespace guest {

/* Whether a costume or weapon model is the PS2's (it starts 08 0c). */
bool is_ps2_model(const Bytes &model);
Bytes convert_ps2_model(const Bytes &model);
/* A Soulcalibur III stage model (its /4 pack's part 0, version 09.0e) as an SC2 Xbox stage model: its static
   pieces in world space on one node, its environment overlays as an environment map on the sections beneath. */
Bytes convert_sc3_stage(const Bytes &model);
/* The same stage drawn in software (for its stage-select picture): width x height RGB, row-major, seen from eye
   towards target with hfov degrees across. */
std::vector<std::array<uint8_t, 3>> render_sc3_stage(const Bytes &model, uint32_t width, uint32_t height,
                                                     const std::array<double, 3> &eye, const std::array<double, 3> &target,
                                                     double hfov);

} // namespace guest

#endif
