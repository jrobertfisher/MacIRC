/*
 * Copyright (c) 2021 joshua stein <jcs@jcs.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#ifndef __SETTINGS_H__
#define __SETTINGS_H__

#include "stdint.h"

#define SETTINGS_FILENAME		"\pMacIRC Preferences"
#define SETTINGS_FILE_CREATOR	'MIRC'

#define CONNECT_DLOG_ID			128
#define CONNECT_SERVER_ID		2
#define CONNECT_PORT_ID			3
#define CONNECT_PASSWORD_ID		4
#define CONNECT_NICK_ID			5
#define CONNECT_IDENT_ID		6
#define CONNECT_REALNAME_ID		7
#define CONNECT_HIDE_MOTD_ID	8
#define CONNECT_CHANNEL_ID		9
#define CONNECT_TLS_ID			18

#define DEFAULT_SERVER_NAME		"irc.libera.chat"
#define DEFAULT_PORT			"6697"
#define DEFAULT_IDENT			"macirc"
#define DEFAULT_REALNAME		"A Macintosh User"
#define DEFAULT_CHANNEL			"#cyberpals"
#define DEFAULT_HIDE_MOTD		"0"
#define DEFAULT_TLS				"1"

#define SETTINGS_DLOG_ID		129
/* File > Settings items (DITL 131) */
#define SETTINGS_USE_TABS_ID		2
#define SETTINGS_SHOW_USERLIST_ID	3
#define SETTINGS_TIMESTAMPS_ID		4
#define SETTINGS_AUTOCONNECT_ID		5
#define SETTINGS_AUTOEXEC_ID		6
#define SETTINGS_QUIT_MSG_ID		7
#define SETTINGS_AWAY_MSG_ID		8
#define SETTINGS_FINGER_ID		9
#define SETTINGS_SOUNDS_ID		10
#define SETTINGS_DCC_AUTO_ID		11
#define SETTINGS_DCC_PASSIVE_ID		12

/* the MacIRC Preferences file: this struct as it is in memory. A file
   with another version or size is ignored (MacIRC starts from the
   Connect dialog) rather than misread. */
struct settings {
	short version;
#define SETTINGS_VERSION	1
	char server[64];
	unsigned short port;
	char password[32];
	char nick[32];
	char ident[32];
	char realname[32];
	char channel[32];
	unsigned char hide_motd;
	unsigned char tls;		/* a secure connection */
	unsigned char use_tabs;		/* channels in tabs, not windows */
	unsigned long ignores;
	/* File > Settings */
	unsigned char autoconnect;	/* connect at launch */
	unsigned char show_userlist;	/* the Users window */
	unsigned char timestamps;	/* [hh:mm] on each message */
	unsigned char sounds;		/* play sounds for events */
	unsigned char dcc_auto;		/* accept DCC files without asking */
	unsigned char dcc_passive;	/* passive DCC (behind a router) */
	char autoexec[200];		/* commands run after connecting, ;-separated */
	char quit_msg[100];		/* blank: "MacIRC 1.0 on a <Mac>" */
	char away_msg[100];		/* /away with no message */
	char finger[100];		/* CTCP FINGER reply */
};

extern struct settings settings;

bool settings_load(void);
void settings_save(struct settings *tsettings);
bool connect_dialog(bool use_defaults);
bool settings_dialog(bool use_defaults);

#endif