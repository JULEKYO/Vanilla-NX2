// SPDX-License-Identifier: GPL-2.0-only
#ifndef VANILLA_SWITCH2_SETTINGS_H
#define VANILLA_SWITCH2_SETTINGS_H
#include <stdbool.h>
#include <stdint.h>
#include "vanilla.h"
typedef struct {
    uint32_t server,wiiu_server,cemu_server;
    uint8_t region,backend;
    bool paired,sharp_filter;
    vanilla_connection_t pairing;
} SavedSettings;
typedef struct { int slot; uint32_t generation; } SettingsJournal;
typedef enum { SETTINGS_DEFAULT, SETTINGS_CURRENT, SETTINGS_LEGACY, SETTINGS_DAMAGED } SettingsLoad;
void settings_defaults(SavedSettings *s);
SettingsLoad settings_load(const char *base,SavedSettings *s,SettingsJournal *journal);
bool settings_save(const char *base,const SavedSettings *s,SettingsJournal *journal);
#endif
