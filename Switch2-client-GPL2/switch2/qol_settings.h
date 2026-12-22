/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_QOL_SETTINGS_H
#define VANILLA_QOL_SETTINGS_H
#include "qol.h"
typedef struct {int slot;uint32_t generation;} QolJournal;
typedef enum { QOL_LOAD_DEFAULT,QOL_LOAD_CURRENT,QOL_LOAD_DAMAGED } QolLoad;
QolLoad qol_load(const char *base,bool legacy_sharp,QolSettings*s,QolJournal*j);
bool qol_save(const char *base,const QolSettings*s,QolJournal*j);
#endif
