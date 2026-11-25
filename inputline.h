/*
 * MacIRC: the Input Line, a single window along the bottom of the screen
 * where you type, as in Ircle. What you type goes to the channel or private
 * chat window in front (its tab); keys typed in any chat window land here.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_INPUTLINE_H
#define MACIRC_INPUTLINE_H

#include "focusable.h"

void inputline_init(void);

/* a key typed in any MacIRC window */
void inputline_key(struct focusable *from, EventRecord *event);

/* the label ("nick talking to #chan on server") needs redrawing */
void inputline_retarget(void);

/* the chat window typing goes to (the frontmost), or NULL */
struct chatter * inputline_target(void);

/* puts text in the Input Line, ready to finish and send */
void inputline_set_text(const char *text);

#endif
