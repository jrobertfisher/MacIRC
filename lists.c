/*
 * MacIRC: the people and words lists (File > Settings > Lists, and the
 * /ignore and /notify commands), kept in "Mac#IRC Lists" in the
 * Preferences folder as plain text:
 *
 *   ignore: spammer baduser!*@*.example.net
 *   highlight: macirc retro
 *   notify: friend1 friend2
 *
 * Entries are separated by spaces or commas.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <Folders.h>
#include "lists.h"
#include "util.h"

#define LISTS_FILE	"\pMac#IRC Lists"

char lists_ignore[LISTS_LEN];
char lists_highlight[LISTS_LEN];
char lists_notify[LISTS_LEN];

static const struct {
	const char *key;
	char *list;
} lists[] = {
	{ "ignore", lists_ignore },
	{ "highlight", lists_highlight },
	{ "notify", lists_notify },
};

static bool
lists_spec(FSSpec *spec)
{
	short vref;
	long dirid;
	OSErr err;

	if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder,
	  &vref, &dirid) != noErr)
		return false;
	err = FSMakeFSSpec(vref, dirid, LISTS_FILE, spec);
	return err == noErr || err == fnfErr;
}

void
lists_load(void)
{
	FSSpec spec;
	short ref, i;
	long n;
	char buf[LISTS_LEN * 3 + 64], *p, *line, *colon;

	lists_ignore[0] = lists_highlight[0] = lists_notify[0] = '\0';
	if (!lists_spec(&spec) || FSpOpenDF(&spec, fsRdPerm, &ref) != noErr)
		return;
	n = sizeof(buf) - 1;
	FSRead(ref, &n, buf);
	FSClose(ref);
	buf[n] = '\0';
	p = buf;
	while ((line = strsep(&p, "\r\n")) != NULL) {
		if ((colon = strchr(line, ':')) == NULL)
			continue;
		*colon++ = '\0';
		while (*colon == ' ')
			colon++;
		for (i = 0; i < (short)nitems(lists); i++)
			if (strcmp(line, lists[i].key) == 0)
				strlcpy(lists[i].list, colon, LISTS_LEN);
	}
}

void
lists_save(void)
{
	FSSpec spec;
	short ref, i;
	long n;
	char buf[LISTS_LEN * 3 + 64];

	buf[0] = '\0';
	for (i = 0; i < (short)nitems(lists); i++) {
		strlcat(buf, lists[i].key, sizeof(buf));
		strlcat(buf, ": ", sizeof(buf));
		strlcat(buf, lists[i].list, sizeof(buf));
		strlcat(buf, "\r", sizeof(buf));
	}
	if (!lists_spec(&spec))
		return;
	FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
	if (FSpOpenDF(&spec, fsWrPerm, &ref) != noErr)
		return;
	n = strlen(buf);
	FSWrite(ref, &n, buf);
	SetEOF(ref, n);
	FSClose(ref);
}

/* the next entry in a list (separated by spaces or commas), into out;
   returns where to carry on, or NULL at the end */
const char *
lists_next(const char *p, char *out, size_t size)
{
	size_t n = 0;

	while (*p == ' ' || *p == ',')
		p++;
	if (*p == '\0')
		return NULL;
	while (*p && *p != ' ' && *p != ',') {
		if (n + 1 < size)
			out[n++] = *p;
		p++;
	}
	out[n] = '\0';
	return p;
}

/* does s match pattern (* any run, ? any one), ignoring case? */
static bool
wild_match(const char *pat, const char *s)
{
	for (; *pat; pat++, s++) {
		if (*pat == '*') {
			while (*pat == '*')
				pat++;
			if (*pat == '\0')
				return true;
			for (; *s; s++)
				if (wild_match(pat, s))
					return true;
			return false;
		}
		if (*s == '\0')
			return false;
		if (*pat != '?' && tolower((unsigned char)*pat) !=
		  tolower((unsigned char)*s))
			return false;
	}
	return *s == '\0';
}

bool
lists_ignored(const char *nick, const char *user, const char *host)
{
	char entry[100], full[200];
	const char *p = lists_ignore;

	snprintf(full, sizeof(full), "%s!%s@%s", nick ? nick : "",
	  user ? user : "", host ? host : "");
	while ((p = lists_next(p, entry, sizeof(entry))) != NULL) {
		if (strchr(entry, '!') || strchr(entry, '@')) {
			if (wild_match(entry, full))
				return true;
		} else if (nick && wild_match(entry, nick))
			return true;	/* just a nick */
	}
	return false;
}

bool
lists_highlighted(const char *text)
{
	char word[64];
	const char *p = lists_highlight, *hit;
	size_t n;

	while ((p = lists_next(p, word, sizeof(word))) != NULL) {
		n = strlen(word);
		/* the word on its own, not inside another */
		for (hit = strcasestr(text, word); hit;
		  hit = strcasestr(hit + 1, word))
			if ((hit == text || !isalnum((unsigned char)hit[-1])) &&
			  !isalnum((unsigned char)hit[n]))
				return true;
	}
	return false;
}

bool
lists_contains(const char *list, const char *entry)
{
	char e[100];
	const char *p = list;

	while ((p = lists_next(p, e, sizeof(e))) != NULL)
		if (strcasecmp(e, entry) == 0)
			return true;
	return false;
}

bool
lists_add(char *list, const char *entry)
{
	if (lists_contains(list, entry))
		return false;
	if (strlen(list) + strlen(entry) + 2 >= LISTS_LEN)
		return false;
	if (list[0])
		strlcat(list, " ", LISTS_LEN);
	strlcat(list, entry, LISTS_LEN);
	lists_save();
	return true;
}

bool
lists_remove(char *list, const char *entry)
{
	char out[LISTS_LEN], e[100];
	const char *p = list;
	bool found = false;

	out[0] = '\0';
	while ((p = lists_next(p, e, sizeof(e))) != NULL) {
		if (strcasecmp(e, entry) == 0) {
			found = true;
			continue;
		}
		if (out[0])
			strlcat(out, " ", sizeof(out));
		strlcat(out, e, sizeof(out));
	}
	if (found) {
		strlcpy(list, out, LISTS_LEN);
		lists_save();
	}
	return found;
}
