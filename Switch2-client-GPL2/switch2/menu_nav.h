// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_MENU_NAV_H
#define VANILLA_MENU_NAV_H
#include <stdbool.h>
#include <stdint.h>
/* libnx left-stick values are signed +/-32767. Navigation does not alter
 * input sent to the game. Require neutral when opening or returning to a menu. */
typedef struct {
    int direction;
    uint32_t next_ms;
    bool armed;
} MenuNav;
typedef struct { int dx,dy; } MenuMove;
void menu_nav_reset(MenuNav *state);
MenuMove menu_nav_update(MenuNav *state,int32_t x,int32_t y,uint32_t now_ms);
unsigned menu_pair_move(unsigned focus,MenuMove move);
#endif
