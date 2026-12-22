/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_SWITCH2_UI_H
#define VANILLA_SWITCH2_UI_H
#include <stdbool.h>
#include <stdint.h>
#include "qol.h"

enum { UI_WIDTH = 1280, UI_HEIGHT = 720 };
/* UI_BACKEND_NATIVE uses the console's GamePad radio mode.
 * UI_BACKEND_LAN uses a homebrew Wii U network endpoint.
 * UI_BACKEND_PIPE is the original Vanilla Pipe bridge. */
typedef enum { UI_BACKEND_NATIVE, UI_BACKEND_LAN, UI_BACKEND_PIPE, UI_BACKEND_CEMU, UI_BACKEND_COUNT } UiBackend;
typedef enum { UI_HOME, UI_SETUP, UI_QOL, UI_PAIR_SYMBOLS, UI_PAIR_WAIT, UI_CONNECT_WAIT } UiPage;
typedef enum {
    UI_ACTION_NONE, UI_ACTION_NATIVE, UI_ACTION_LAN, UI_ACTION_PIPE, UI_ACTION_CEMU,
    UI_ACTION_ADDRESS, UI_ACTION_PAIR, UI_ACTION_CONNECT,
    UI_ACTION_PREV_REGION, UI_ACTION_NEXT_REGION, UI_ACTION_EXIT,
    UI_ACTION_SPADE, UI_ACTION_HEART, UI_ACTION_DIAMOND, UI_ACTION_CLUB, UI_ACTION_CANCEL, UI_ACTION_DIAGNOSTICS, UI_ACTION_STATUS, UI_ACTION_FILTER, UI_ACTION_SETUP, UI_ACTION_STATS, UI_ACTION_PAIR_PAGE, UI_ACTION_CONNECT_PAGE, UI_ACTION_QOL, UI_ACTION_FRAME_LIMIT, UI_ACTION_VOLUME, UI_ACTION_MENU_MUSIC, UI_ACTION_QOL_RESET
} UiAction;
typedef struct {
    UiPage page;
    UiBackend backend;
    const char *address;
    const char *local_ip;
    const char *region;
    const char *note;
    const char *availability[UI_BACKEND_COUNT];
    bool paired,sharp_filter,stats_enabled;
    QolSettings qol;
    bool address_set;
    bool network_ready;
    /* Set native/LAN capability only after backend has actually checked it. */
    bool backend_ready[UI_BACKEND_COUNT];
    unsigned code, count;
    unsigned focus; /* visible action selection or pairing symbol */
} UiState;

/* RGBA8888, with byte stride per row, surface >= 1280x720. */
void ui_render(void *pixels, uint32_t stride, const UiState *state);
void ui_stream_stats(void *pixels,uint32_t stride,const char *one,const char *two,const char *three);
UiAction ui_hit(const UiState *state, int x, int y);
unsigned ui_action_count(const UiState *state);
UiAction ui_select_action(const UiState *state,unsigned focus);
unsigned ui_move_focus(const UiState *state,unsigned focus,int dx,int dy);
const char *ui_backend_name(UiBackend backend);
#endif
