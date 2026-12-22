// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_PIPE_MOTION_H
#define VANILLA_PIPE_MOTION_H
#include "lan_client.h"
#include "vanilla.h"
/* Undo the HID->DSU axis permutation, then use the upstream Vanilla GUI's
 * SDL representation: acceleration away from gravity in m/s², angular
 * velocity in rad/s. Native sample uses gravity direction (flat -Z).
 * Real Wii U axis/calibration validation remains a hardware test. */
static inline void pipe_motion_submit(const LanInput *m)
{
    if (!m || !m->motion_valid) { vanilla_set_motion(NULL,NULL); return; }
    const float a_scale=9.80665f/2048.0f;
    const float g_scale=0.017453292519943295f/16.0f;
    const float a[]={-m->accel[0]*a_scale,m->accel[2]*a_scale,-m->accel[1]*a_scale};
    const float g[]={m->gyro[0]*g_scale,m->gyro[2]*g_scale,-m->gyro[1]*g_scale};
    vanilla_set_motion(a,g);
}
#endif
