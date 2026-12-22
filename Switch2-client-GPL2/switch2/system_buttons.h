// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_SYSTEM_BUTTONS_H
#define VANILLA_SYSTEM_BUTTONS_H
#include <stdbool.h>
void system_buttons_start(void);
void system_buttons_stop(void);
bool system_buttons_home(void);
/* Thread-safe, read-only snapshot for independent input sampling. */
bool system_buttons_home_snapshot(void);
bool system_buttons_take_back(void);
#endif
