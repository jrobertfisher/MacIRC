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

#define SETTINGS_FILENAME		"\pMac#IRC Preferences"
#define SETTINGS_FILE_CREATOR	'MIRC'

#define MAX_SERVERS		20
#include <stddef.h>
#define NFKEYS		12
#define MAX_SOUNDS		8	/* PREFS_NSOUNDS, prefs_ui.h */

/* sound events (the Sounds tab's rows, in order) */
enum { SND_PRIVMSG, SND_MENTION, SND_JOIN, SND_PART, SND_KICK, SND_MODE,
	SND_INVITE, SND_PING };

/* a saved server (the Servers tab) */
struct server_entry {
	char name[32];			/* e.g. "Blinkenlights" */
	char host[64];
	unsigned short port;
	unsigned char tls;
	unsigned char hide_motd;
	char password[32];
	char channels[64];		/* joined after connecting, e.g. "#mac,#retro" */
};

/* a server operator login, remembered for a server (Admin > Server
   Operator); the password is scrambled in the file, as servers' are */
#define MAX_OPERS	8
struct oper_entry {
	char host[64];			/* "address:port"; blank: unused */
	char name[32];
	char password[32];
	unsigned char autologin;	/* log in on connecting */
};

/* the MacIRC Preferences file: this struct as it is in memory. A file of
   another version or size is ignored (MacIRC starts from Settings, with
   the defaults) rather than misread. */
/* a SASL login for a server, by its address and port (the server
   editor's Account): the account
   is logged in to as Mac#IRC connects; the password is kept as other
   passwords are (see secret.h) */
struct sasl_entry {
	char host[64];			/* "address:port"; blank: unused */
	char account[32];
	char password[64];
};

struct settings {
	short version;
#define SETTINGS_VERSION	1
	/* Servers */
	struct server_entry servers[MAX_SERVERS];
	short nservers;
	short default_server;
	unsigned char autoconnect;	/* connect to the default at launch */
	unsigned char mode_invisible;	/* +i */
	unsigned char mode_wallops;	/* +w */
	unsigned char mode_snotice;	/* +s */
	struct oper_entry opers[MAX_OPERS];	/* Admin > Server Operator */
	/* User */
	char nick[32];
	char alt_nick[32];		/* tried when nick is taken */
	char ident[32];
	char realname[64];
	char autoexec[200];		/* commands after connecting, ;-separated */
	char quit_msg[100];		/* blank: "Mac#IRC <version> on a <Mac>" */
	char away_msg[100];		/* /away with no message */
	char finger[100];		/* CTCP FINGER reply (blank: real name) */
	unsigned long ignores;		/* View menu: ignore joins, quits */
	/* Interface */
	unsigned char use_tabs;		/* channels in tabs, not windows */
	unsigned char show_userlist;	/* the Users window */
	unsigned char timestamps;	/* [hh:mm] on each message */
	unsigned char mirc_colors;	/* show mIRC colors and formatting */
	unsigned char nick_colors;	/* each nick its own color */
	char font_name[32];		/* blank: Geneva */
	unsigned char options;		/* OPT_ below */
#define OPT_NO_KEYCHAIN	0x01	/* Servers: passwords in MacIRC's own
				   encrypted file, not the Keychain */
#define OPT_NO_RECONNECT 0x02	/* Servers: don't reconnect after a drop */
	short font_size;
	RGBColor col_own, col_other, col_priv, col_event;
	unsigned char ask_quit;		/* File > Quit asks for a farewell */
	/* Sounds */
	unsigned char sounds;		/* play sounds at all */
	unsigned char sound_on[MAX_SOUNDS];
	char sound_name[MAX_SOUNDS][32];	/* a 'snd ' resource's name */
	/* DCC */
	unsigned char dcc_passive;
	unsigned char dcc_auto;
	/* CTCP */
	unsigned char ctcp_version, ctcp_ping, ctcp_time, ctcp_finger,
	    ctcp_clientinfo, ctcp_flood;
	char version_reply[100];	/* blank: "Mac#IRC <version> on a <Mac>" */
	/* Keys */
	char fkeys[NFKEYS][80];		/* F1-F12: text or commands */
	/* Servers: SASL logins (last, so adding them only lengthened the
	   file) */
	struct sasl_entry sasl[MAX_SERVERS];
};

/* the SASL login for host (with an account), or NULL */
struct sasl_entry *settings_find_sasl(const char *host, unsigned short port);
void server_key(char *out, size_t size, const char *host, unsigned short port);

/* the saved operator login for host, or NULL */
struct oper_entry *settings_find_oper(const char *host, unsigned short port);

extern struct settings settings;

/* a saved password, or "" if it couldn't be fetched (its field then
   holds just a marker saying where it is: see secret.h) */
#define settings_pw_unavailable(f)	((unsigned char)(f)[0] < ' ' && (f)[0])
#define settings_pw(f)	(settings_pw_unavailable(f) ? "" : (f))

/* loads the preferences (false: none saved yet; the defaults are set) */
bool settings_load(void);
void settings_save(struct settings *tsettings);
void settings_defaults(struct settings *t);

/* sorts the servers by name; *follow (if given) tracks an index */
void settings_sort_servers(struct settings *t, short *follow);

/* the default server, or NULL if there isn't one */
struct server_entry *settings_default_server(void);

/* File > Settings (prefs.c); true if saved. tab: the tab to open on
   (prefs_ui.h's TAB_*), or -1 for the last one used */
bool settings_dialog(short tab);

/* plays a 'snd ' resource by name; blank or missing: the system alert */
void prefs_play_sound(const char *name);

/* File > Connect: choose a saved server (prefs.c); NULL if cancelled */
struct server_entry *connect_dialog(void);

#endif