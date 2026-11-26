/*
 * MacIRC: function keys F1-F12 (and cmd-1 to cmd-0 for F1-F10, for
 * keyboards without them). Each sends its text from File > Settings >
 * Keys to the front chat window, as if typed there: commands separated by
 * ";", with $nick (the person selected in the Users window) and $chan (the
 * front channel) filled in.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include "stdint.h"
#include "fkeys.h"
#include "chatter.h"
#include "irc.h"
#include "settings.h"
#include "inputline.h"
#include "userlist.h"
#include "util.h"

/* the key codes of F1-F12 on Apple keyboards */
static const unsigned char fkey_codes[NFKEYS] = {
	0x7A, 0x78, 0x63, 0x76, 0x60, 0x61, 0x62, 0x64, 0x65, 0x6D, 0x67, 0x6F
};

/* copies src to out, filling in $nick and $chan */
static void
expand(const char *src, char *out, size_t size, const char *nick,
  const char *chan)
{
	size_t o = 0;
	const char *with;

	while (*src && o + 1 < size) {
		with = NULL;
		if (strncmp(src, "$nick", 5) == 0) {
			with = nick;
			src += 5;
		} else if (strncmp(src, "$chan", 5) == 0) {
			with = chan;
			src += 5;
		}
		if (with) {
			while (*with && o + 1 < size)
				out[o++] = *with++;
			continue;
		}
		out[o++] = *src++;
	}
	out[o] = '\0';
}

bool
fkeys_key(EventRecord *event)
{
	unsigned char code = (event->message & keyCodeMask) >> 8;
	char key = event->message & charCodeMask;
	short i;

	if (event->modifiers & cmdKey) {
		/* for keyboards without function keys: cmd-1 to cmd-9 are
		   F1-F9, cmd-0 is F10 */
		if (key < '0' || key > '9')
			return false;
		i = key == '0' ? 9 : key - '1';
	} else {
		if (key != kFunctionKeyCharCode)
			return false;
		for (i = 0; i < NFKEYS; i++)
			if (fkey_codes[i] == code)
				break;
		if (i == NFKEYS)
			return false;
	}
	if (settings.fkeys[i][0] == '\0')
		return (event->modifiers & cmdKey) != 0;	/* nothing set */
	fkeys_run(i);
	return true;
}

void
fkeys_run(short i)
{
	struct chatter *c;
	struct chatter_tab *tab;
	char buf[sizeof(settings.fkeys[0]) * 2], line[200], *p, *cmd;
	const char *nick, *chan;

	if (i < 0 || i >= NFKEYS || settings.fkeys[i][0] == '\0')
		return;

	c = inputline_target();
	if (c == NULL || (tab = c->current_tab) == NULL || tab->conn == NULL) {
		SysBeep(10);
		return;
	}
	nick = userlist_selected_nick();
	if (nick == NULL)
		nick = tab->query_nick[0] ? tab->query_nick : "";
	chan = tab->channel ? tab->channel->name : "";
	if ((strstr(settings.fkeys[i], "$nick") && nick[0] == '\0') ||
	  (strstr(settings.fkeys[i], "$chan") && chan[0] == '\0')) {
		SysBeep(10);		/* nobody selected, or not a channel */
		return;
	}

	expand(settings.fkeys[i], buf, sizeof(buf), nick, chan);
	p = buf;
	while ((cmd = strsep(&p, ";")) != NULL) {
		while (*cmd == ' ')
			cmd++;
		if (*cmd == '\0')
			continue;
		strlcpy(line, cmd, sizeof(line));
		irc_process_input(tab->conn, tab->channel,
		  tab->query_nick[0] ? tab->query_nick : NULL, line);
	}
}
