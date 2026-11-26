/*
 * Copyright (c) 2021-2024 joshua stein <jcs@jcs.org>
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

#include <OSUtils.h>
#include <Files.h>
#include <Folders.h>
#include <Gestalt.h>
#include <Traps.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "settings.h"
#include "secret.h"
#include "util.h"

/*
 * MacIRC: the defaults, for a first launch (and for a file of another
 * version or size). One server to start with, which Settings opens on.
 */
void
settings_defaults(struct settings *t)
{
	short n;
	static const RGBColor own = { 0x6666, 0x0000, 0x9999 },	/* purple */
	    other = { 0, 0, 0 }, priv = { 0xBBBB, 0, 0 },	/* red */
	    event = { 0, 0, 0xBBBB };				/* blue */

	memset(t, 0, sizeof(*t));
	t->version = SETTINGS_VERSION;

	/* well-known networks' main round-robin addresses */
	static const struct { const char *name, *host; unsigned short port;
	    unsigned char tls; } known[] = {
		{ "Libera.Chat",	"irc.libera.chat",	6697, 1 },
		{ "OFTC",		"irc.oftc.net",		6697, 1 },
		{ "Undernet",		"irc.undernet.org",	6667, 0 },
		{ "Undernet (Europe)",	"eu.undernet.org",	6667, 0 },
		{ "Rizon",		"irc.rizon.net",	6697, 1 },
		{ "EFnet",		"irc.efnet.org",	6667, 0 },
		{ "DALnet",		"irc.dal.net",		6667, 0 },
		{ "hackint",		"irc.hackint.org",	6697, 1 },
		{ "hackint (Europe)",	"irc.eu.hackint.org",	6697, 1 },
	};

	t->nservers = sizeof(known) / sizeof(known[0]);
	t->default_server = 0;
	for (n = 0; n < t->nservers; n++) {
		strlcpy(t->servers[n].name, known[n].name,
		  sizeof(t->servers[n].name));
		strlcpy(t->servers[n].host, known[n].host,
		  sizeof(t->servers[n].host));
		t->servers[n].port = known[n].port;
		t->servers[n].tls = known[n].tls;
	}
	settings_sort_servers(t, NULL);	/* Libera.Chat stays the default */
	t->autoconnect = 1;
	t->mode_invisible = 1;

	strlcpy(t->ident, "macirc", sizeof(t->ident));
	strlcpy(t->realname, "A Macintosh User", sizeof(t->realname));
	strlcpy(t->away_msg, "Away", sizeof(t->away_msg));

	t->show_userlist = 1;
	t->timestamps = 1;
	t->mirc_colors = 1;
	t->nick_colors = 1;
	t->font_size = 9;
	t->col_own = own;
	t->col_other = other;
	t->col_priv = priv;
	t->col_event = event;

	t->ask_quit = 1;
	strlcpy(t->fkeys[0], "/whois $nick", sizeof(t->fkeys[0]));
	strlcpy(t->fkeys[1], "/query $nick", sizeof(t->fkeys[1]));
	strlcpy(t->fkeys[2], "/ping $nick", sizeof(t->fkeys[2]));
	strlcpy(t->fkeys[3], "/away", sizeof(t->fkeys[3]));
	strlcpy(t->fkeys[4], "/back", sizeof(t->fkeys[4]));

	t->sounds = 1;
	for (n = 0; n < MAX_SOUNDS; n++)
		t->sound_on[n] = (n == SND_PRIVMSG || n == SND_MENTION ||
		    n == SND_INVITE);

	t->dcc_passive = 1;

	t->ctcp_version = t->ctcp_ping = t->ctcp_time = t->ctcp_finger =
	    t->ctcp_clientinfo = t->ctcp_flood = 1;
}

/* sorts the server list by name (ignoring capitals); the default, and
   *follow if given, keep pointing at the same servers */
void
settings_sort_servers(struct settings *t, short *follow)
{
	short i, j;
	struct server_entry tmp;

	for (i = 1; i < t->nservers; i++) {
		for (j = i; j > 0 && strcasecmp(t->servers[j - 1].name,
		    t->servers[j].name) > 0; j--) {
			tmp = t->servers[j];
			t->servers[j] = t->servers[j - 1];
			t->servers[j - 1] = tmp;
			if (t->default_server == j)
				t->default_server = j - 1;
			else if (t->default_server == j - 1)
				t->default_server = j;
			if (follow && *follow == j)
				*follow = j - 1;
			else if (follow && *follow == j - 1)
				*follow = j;
		}
	}
}

struct server_entry *
settings_default_server(void)
{
	if (settings.nservers <= 0 || settings.default_server < 0 ||
	    settings.default_server >= settings.nservers)
		return NULL;
	return &settings.servers[settings.default_server];
}

/*
 * MacIRC: server passwords are scrambled in the file so they can't be read
 * at a glance. This is NOT encryption: anyone with the file and this source
 * can unscramble them. A scrambled one starts with byte 1.
 */
#define PW_MARK	1

static void
scramble(char *pw, size_t size, bool hide)
{
	static const unsigned char key[] = "MacIRC preferences are not a vault";
	size_t i, n;

	if (hide) {
		n = strlen(pw);
		if (n == 0 || n >= size - 1)
			return;
		memmove(pw + 1, pw, n + 1);
		pw[0] = PW_MARK;
		for (i = 1; i <= n; i++)
			pw[i] ^= key[(i - 1) % (sizeof(key) - 1)] | 0x80;
	} else {
		if ((unsigned char)pw[0] != PW_MARK)
			return;		/* saved before scrambling */
		for (i = 1; i < size && pw[i]; i++)
			pw[i] ^= key[(i - 1) % (sizeof(key) - 1)] | 0x80;
		memmove(pw, pw + 1, size - 1);
		pw[size - 1] = '\0';
	}
}

/* what a server's password is kept under ("address:port"; blank for an
   unused entry) */
static void
pw_server_key(const struct server_entry *s, char *key, size_t size)
{
	if (s->host[0])
		server_key(key, size, s->host, s->port);
	else
		key[0] = '\0';
}

/* a password field, read from the file: fetched from the Keychain or the
   encrypted file (or unscrambled, if it's in the older form) */
static void
pw_load(char *field, size_t size, char kind, const char *host,
  const char *account)
{
	char pw[64];
	char where = field[0];

	if (where == PW_MARK) {
		scramble(field, size, false);
		return;
	}
	if (where != SECRET_IN_KEYCHAIN && where != SECRET_IN_FILE)
		return;
	if (host[0] && secret_get(where, kind, host, account, pw, sizeof(pw))) {
		strlcpy(field, pw, size);
		memset(pw, 0, sizeof(pw));
	} else {
		/* not now: just where it is, kept for next time */
		memset(field, 0, size);
		field[0] = where;
	}
}

/* a password field, for the file: kept in the Keychain or the encrypted
   file, with just where in the field (or scrambled, on a 68000) */
static void
pw_save(char *field, size_t size, char kind, const char *host,
  const char *account, bool use_keychain)
{
	char where;

	if (settings_pw_unavailable(field))
		return;				/* couldn't fetch it: as it was */
	if (field[0] == '\0') {
		if (host[0])
			secret_delete(kind, host, account);
		return;
	}
	if (host[0] && (where = secret_put(kind, host, account, field,
	  use_keychain))) {
		memset(field, 0, size);
		field[0] = where;
		return;
	}
	scramble(field, size, true);
}

bool
settings_load(void)
{
	HParamBlockRec pb = { 0 };
	struct settings tsettings = { 0 };
	char fn[] = SETTINGS_FILENAME;
	char *res;
	short error, vrefnum, prefrefnum;
	long len, rlen, dirid;
	Handle h;
	
	settings_defaults(&settings);
	GetSystemSubfolder(kPreferencesFolderType, true, &vrefnum, &dirid);

	pb.ioParam.ioNamePtr = (StringPtr)&fn;
	pb.ioParam.ioVRefNum = vrefnum;
	pb.ioParam.ioPermssn = fsRdPerm;
	pb.fileParam.ioDirID = dirid;
	error = PBHOpen(&pb, false);
	if (error) {
		if (error != fnfErr)
			panic("Failed reading preferences file %s: %d", PtoCstr(fn),
			  error);
		
		return false;
	}
	
	rlen = len = sizeof(struct settings);
	FSRead(pb.ioParam.ioRefNum, &rlen, &tsettings);
	FSClose(pb.ioParam.ioRefNum);

	/* not this version's file: keep the defaults (MacIRC opens Settings) */
	if (rlen != len || tsettings.version != SETTINGS_VERSION)
		return false;
	
	{
		short i;
		char key[80];
		for (i = 0; i < MAX_SERVERS; i++) {
			pw_server_key(&tsettings.servers[i], key, sizeof(key));
			pw_load(tsettings.servers[i].password,
			  sizeof(tsettings.servers[i].password), SECRET_SERVER,
			  key, NULL);
		}
		for (i = 0; i < MAX_OPERS; i++)
			pw_load(tsettings.opers[i].password,
			  sizeof(tsettings.opers[i].password), SECRET_OPER,
			  tsettings.opers[i].host, tsettings.opers[i].name);
		for (i = 0; i < MAX_SERVERS; i++)
			pw_load(tsettings.sasl[i].password,
			  sizeof(tsettings.sasl[i].password), SECRET_SASL,
			  tsettings.sasl[i].host, tsettings.sasl[i].account);
	}
	settings = tsettings;
	return true;
}

void
settings_save(struct settings *tsettings)
{
	HParamBlockRec pb = { 0 };
	char fn[] = SETTINGS_FILENAME;
	short error, vrefnum, prefrefnum;
	long dirid, len;
	Handle h;
	
	GetSystemSubfolder(kPreferencesFolderType, true, &vrefnum, &dirid);

	pb.ioParam.ioNamePtr = (StringPtr)&fn;
	pb.ioParam.ioVRefNum = vrefnum;
	pb.fileParam.ioDirID = dirid;
	error = PBHCreate(&pb, false);
	if (error && error != dupFNErr)
		goto create_failed;
	if (!error) {
		memset(&pb, 0, sizeof(pb));
		pb.ioParam.ioNamePtr = (StringPtr)&fn;
		pb.ioParam.ioVRefNum = vrefnum;
		pb.fileParam.ioDirID = dirid;
		if ((error = PBHGetFInfo(&pb, false)))
			goto create_failed;
		
		pb.fileParam.ioDirID = dirid; /* required after PBHGetFInfo */
		pb.fileParam.ioFlFndrInfo.fdType = 'pref';
		pb.fileParam.ioFlFndrInfo.fdCreator = SETTINGS_FILE_CREATOR;
		if ((error = PBHSetFInfo(&pb, false)))
			goto create_failed;
		
		memset(&pb, 0, sizeof(pb));
		pb.ioParam.ioVRefNum = vrefnum;
		PBFlushVol(&pb, false);
	}

	memset(&pb, 0, sizeof(pb));
	pb.ioParam.ioNamePtr = (StringPtr)&fn;
	pb.ioParam.ioVRefNum = vrefnum;
	pb.ioParam.ioPermssn = fsWrPerm;
	pb.fileParam.ioDirID = dirid;
	error = PBHOpen(&pb, false);
	if (error)
		goto create_failed;

	len = sizeof(struct settings);
	tsettings->version = SETTINGS_VERSION;
	{
		/* MacIRC: write a copy with the passwords scrambled */
		static struct settings out;
		short i;
		char key[80];
		out = *tsettings;
		for (i = 0; i < MAX_SERVERS; i++) {
			pw_server_key(&out.servers[i], key, sizeof(key));
			pw_save(out.servers[i].password,
			  sizeof(out.servers[i].password), SECRET_SERVER,
			  key, NULL, !(out.options & OPT_NO_KEYCHAIN));
		}
		for (i = 0; i < MAX_OPERS; i++)
			pw_save(out.opers[i].password,
			  sizeof(out.opers[i].password), SECRET_OPER,
			  out.opers[i].host, out.opers[i].name, !(out.options & OPT_NO_KEYCHAIN));
		for (i = 0; i < MAX_SERVERS; i++)
			pw_save(out.sasl[i].password,
			  sizeof(out.sasl[i].password), SECRET_SASL,
			  out.sasl[i].host, out.sasl[i].account,
			  !(out.options & OPT_NO_KEYCHAIN));
		FSWrite(pb.ioParam.ioRefNum, &len, &out);
		memset(&out, 0, sizeof(out));
	}
	FSClose(pb.ioParam.ioRefNum);
	
	return;
	
create_failed:
	panic("Failed creating preferences file %s: %d", PtoCstr(fn), error);
}


struct oper_entry *
settings_find_oper(const char *host, unsigned short port)
{
	char key[sizeof(settings.opers[0].host)];
	short i;

	server_key(key, sizeof(key), host, port);
	for (i = 0; i < MAX_OPERS; i++)
		if (settings.opers[i].host[0] &&
		  strcasecmp(settings.opers[i].host, key) == 0)
			return &settings.opers[i];
	return NULL;
}

/* what a server's logins (account, operator) are kept under:
   "address:port" */
void
server_key(char *out, size_t size, const char *host, unsigned short port)
{
	snprintf(out, size, "%s:%u", host, (unsigned int)port);
}

struct sasl_entry *
settings_find_sasl(const char *host, unsigned short port)
{
	char key[sizeof(settings.sasl[0].host)];
	short i;

	server_key(key, sizeof(key), host, port);

	for (i = 0; i < MAX_SERVERS; i++)
		if (settings.sasl[i].host[0] && settings.sasl[i].account[0] &&
		  strcasecmp(settings.sasl[i].host, key) == 0)
			return &settings.sasl[i];
	return NULL;
}
