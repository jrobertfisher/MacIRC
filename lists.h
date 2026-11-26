/*
 * MacIRC: the ignore, highlight and notify lists. See lists.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_LISTS_H
#define MACIRC_LISTS_H

#include <stddef.h>
#include "stdint.h"

#define LISTS_LEN	400

extern char lists_ignore[LISTS_LEN];	/* nicks or nick!user@host masks */
extern char lists_highlight[LISTS_LEN];	/* words, besides my nick */
extern char lists_notify[LISTS_LEN];	/* nicks to watch for */

void lists_load(void);
void lists_save(void);

/* the next entry after p into out; NULL at the end */
const char *lists_next(const char *p, char *out, size_t size);

/* is this person on the ignore list? */
bool lists_ignored(const char *nick, const char *user, const char *host);

/* does text have one of the highlight words? */
bool lists_highlighted(const char *text);

bool lists_contains(const char *list, const char *entry);

/* add to or take from a list (and save); false if nothing changed */
bool lists_add(char *list, const char *entry);
bool lists_remove(char *list, const char *entry);

#endif
