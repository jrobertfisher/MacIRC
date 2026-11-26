/*
 * MacIRC: function keys F1-F12, set in File > Settings > Keys.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_FKEYS_H
#define MACIRC_FKEYS_H

/* a keyDown event: true if it was a function key (or cmd-digit) and
   was handled */
bool fkeys_key(EventRecord *event);

/* runs shortcut i (0 is F1) */
void fkeys_run(short i);

#endif
