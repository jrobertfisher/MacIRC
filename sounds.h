/*
 * MacIRC: sounds from the "Sounds" folder next to MacIRC and the System.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_SOUNDS_H
#define MACIRC_SOUNDS_H

/* opens the sound files in the Sounds folder */
void sounds_init(void);

/* adds every sound's name (system, then the Sounds folder) to a menu */
void sounds_append_menu(MenuHandle m);

/* plays a sound by name; blank or missing: the system alert */
void sounds_play(const char *name);

/* plays the sound for an event (SND_*, settings.h) if it's turned on */
void sounds_event(short event);

#endif
