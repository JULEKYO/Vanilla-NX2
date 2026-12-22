// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_MENU_MUSIC_H
#define VANILLA_MENU_MUSIC_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
bool menu_music_open(void);
size_t menu_music_read(int16_t *pcm,size_t frames);
void menu_music_close(void);
#endif
