/*
 * MacIRC: remembered window positions and sizes. See winpos.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_WINPOS_H
#define MACIRC_WINPOS_H

#include "stdint.h"

void winpos_load(void);
void winpos_save(void);

/* the saved content area (screen coordinates) for key, if usable */
bool winpos_get(const char *key, Rect *r);

/* notes where w is now, under key */
void winpos_remember(const char *key, WindowPtr w);

#endif
