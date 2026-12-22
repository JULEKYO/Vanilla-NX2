// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_MOTION_SENSOR_H
#define VANILLA_MOTION_SENSOR_H
#include "lan_client.h"

/* Convert one real Npad sample to DSU frame: acceleration G, gyro deg/s,
 * signed int16 fixed-point. No synthetic default/fallback sensor data. */
bool motion_convert_sample(const float accel[3],const float gyro_rps[3],uint64_t time_us,LanInput *out);
#if defined(__SWITCH__)
#include <switch.h>
/* Owner must be one input thread, or main after the worker has joined.
 * Starts a standard HID sensor only for currently selected Npad; restarts
 * on hot-plug/style change, no global/privileged service APIs. */
void motion_sensor_read(const PadState *pad,uint64_t now_us,LanInput *out);
void motion_sensor_stop(void);
#endif
#endif
