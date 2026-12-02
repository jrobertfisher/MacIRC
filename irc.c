/*
 * Copyright (c) 2021-2022 joshua stein <jcs@jcs.org>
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

#include <ctype.h>
#include <string.h>
#include <stdarg.h>

#include "chatter.h"
#include "irc.h"
#include "settings.h"
#include "debuglog.h"
#include "pin.h"
#include "userlist.h"
#include "chanadmin.h"
#include "utf8.h"
#include "oper.h"
#include "sounds.h"
#include "dcc.h"

short irc_recv(struct irc_connection *conn);
size_t irc_send(struct irc_connection *conn, char *line, size_t size);
size_t irc_printf(struct irc_connection *conn, const char *format, ...);
char * irc_get_line(struct irc_connection *conn, size_t *retsize);
struct irc_user * irc_parse_user(char *str);
bool irc_can_send(struct irc_connection *conn);
struct irc_channel * irc_find_channel(struct irc_connection *conn,
  char *channame);
void irc_register(struct irc_connection *conn);
bool irc_process_server(struct irc_connection *conn);
struct irc_channel * irc_create_channel(struct irc_connection *conn,
  char *channame);
void irc_quit_with_message(struct irc_connection *conn, char *str);
void irc_dealloc_channel(struct irc_channel *channel);
void irc_set_active_channel(struct irc_connection *conn, char *channame);
void irc_buffer_names(struct irc_channel *channel, char *line);
void irc_parse_buffered_names(struct irc_channel *channel);
void irc_add_nick_to_channel(struct irc_channel *channel, char *nick,
  short flags, short count_hint);
void irc_remove_nick_from_channel(struct irc_channel *channel, char *nick);
bool irc_nick_is_in_channel(struct irc_channel *channel, char *nick);
void irc_change_user_nick(struct irc_connection *conn,
  struct irc_channel *channel, struct irc_user *user, char *nick);
bool irc_parse_channel_mode_change(struct irc_channel *channel, char *mode,
  char *args);
void irc_do_mode_to_users(struct irc_connection *conn, char *channel_name,
  char *mode, char *nicks);

#define IRC_CAN_SEND(conn) ((conn)->send_pb.ioResult <= 0)

static void irc_run_autoexec(struct irc_connection *conn);

/* MacIRC: Settings > CTCP's "Ignore floods": true if this is more than the
   4th request in 10 seconds */
static bool
irc_ctcp_flooded(struct irc_connection *conn)
{
	unsigned long now = TickCount();
	short i;

	if (!settings.ctcp_flood)
		return false;
	if (now - conn->ctcp_times[0] < 10 * 60)
		return true;
	for (i = 0; i < 3; i++)
		conn->ctcp_times[i] = conn->ctcp_times[i + 1];
	conn->ctcp_times[3] = now;
	return false;
}

static char *irc_reply_dest(struct irc_connection *conn, const char *nick);
static void irc_parse_isupport(struct irc_connection *conn,
  struct irc_msg *msg);
static void irc_send_queued(struct irc_connection *conn);
static void irc_sasl_cap(struct irc_connection *conn, struct irc_msg *msg);
static void irc_sasl_send_login(struct irc_connection *conn);
static void irc_sasl_end(struct irc_connection *conn, const char *failed);
static void irc_schedule_reconnect(struct irc_connection *conn);
static void irc_notify_start(struct irc_connection *conn);
static void irc_notify_poll(struct irc_connection *conn);
static void irc_notify_ison(struct irc_connection *conn,
  const char *online);
static void irc_sendq_clear(struct irc_connection *conn);

struct irc_connections_head irc_connections_list =
  SLIST_HEAD_INITIALIZER(irc_connections_list);

/* ------------------------------------------------------------------ */
/* MacIRC: TLS (port 6697) over MacTCP                                */
/* ------------------------------------------------------------------ */

#define IRC_TLS_PORT		6697
#define KNOWN_SERVERS_FILE	"\pMac#IRC Known Servers"

/* tls.c's send function: MacTCP, synchronously (TLS records are small) */
static int
irc_tls_send(void *ctx, const unsigned char *buf, size_t len)
{
	struct irc_connection *conn = (struct irc_connection *)ctx;
	wdsEntry wds[2];
	TCPiopb pb;

	if (len > 8192)
		len = 8192;
	memset(&wds, 0, sizeof(wds));
	wds[0].ptr = (Ptr)buf;
	wds[0].length = len;
	if (_TCPSend(&pb, conn->stream, wds, NULL, NULL, false) != noErr)
		return MBEDTLS_ERR_NET_SEND_FAILED;
	return (int)len;
}

/* tls.c's receive function: whatever MacTCP has, without waiting */
static int
irc_tls_recv(void *ctx, unsigned char *buf, size_t len)
{
	struct irc_connection *conn = (struct irc_connection *)ctx;
	TCPiopb pb;
	unsigned short rlen;

	if (_TCPStatus(&pb, conn->stream, &conn->status_pb, NULL, NULL,
	  false) != noErr)
		return MBEDTLS_ERR_NET_RECV_FAILED;
	if (conn->status_pb.amtUnreadData == 0) {
		if (conn->status_pb.connectionState != ConnectionStateEstablished)
			return MBEDTLS_ERR_SSL_CONN_EOF;
		return MBEDTLS_ERR_SSL_WANT_READ;
	}
	rlen = conn->status_pb.amtUnreadData;
	if (rlen > len)
		rlen = len;
	if (_TCPRcv(&pb, conn->stream, (Ptr)buf, &rlen, NULL, NULL,
	  false) != noErr)
		return MBEDTLS_ERR_NET_RECV_FAILED;
	return rlen;
}

static void
irc_tls_idle(void)
{
	SystemTask();
}

/* TLS needs 32-bit multiply (68020 or later, or a Power Mac) */
static bool
irc_tls_cpu_ok(void)
{
	long cpu;

	if (Gestalt(gestaltProcessorType, &cpu) != noErr)
		return true;    /* no Gestalt: assume a Power Mac's emulator */
	return cpu != gestalt68000 && cpu != gestalt68010;
}

/* the known-servers list: read it into a C string (NULL if none) */
static char *
irc_pins_load(void)
{
	short vref, ref;
	long dir, len;
	FSSpec spec;
	char *text;

	GetSystemSubfolder(kPreferencesFolderType, true, &vref, &dir);
	if (FSMakeFSSpec(vref, dir, KNOWN_SERVERS_FILE, &spec) != noErr)
		return NULL;
	if (FSpOpenDF(&spec, fsRdPerm, &ref) != noErr)
		return NULL;
	GetEOF(ref, &len);
	if (len > 32768)
		len = 32768;
	text = xmalloc(len + 1);
	if (text != NULL) {
		FSRead(ref, &len, text);
		text[len] = '\0';
	}
	FSClose(ref);
	return text;
}

static void
irc_pins_save(const char *text)
{
	short vref, ref;
	long dir, len = strlen(text);
	FSSpec spec;
	OSErr err;

	GetSystemSubfolder(kPreferencesFolderType, true, &vref, &dir);
	err = FSMakeFSSpec(vref, dir, KNOWN_SERVERS_FILE, &spec);
	if (err == fnfErr)
		FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
	if (FSpOpenDF(&spec, fsRdWrPerm, &ref) != noErr)
		return;
	SetEOF(ref, 0);
	FSWrite(ref, &len, text);
	FSClose(ref);
}

/* MacIRC: while a certificate question is up, Mac#IRC's windows behind it
   still redraw (the question says the fingerprint is in the window; an alert
   on its own drops their update events), and Return or Enter chooses the
   default button, as in any alert */
static pascal bool
irc_tls_filter(DialogPtr dlg, EventRecord *event, short *hit)
{
	WindowPtr win;
	struct focusable *f;
	GrafPtr old_port;
	ControlHandle ihandle;
	Rect irect;
	short itype, def;
	unsigned long t;
	char key;

	switch (event->what) {
	case updateEvt:
	case activateEvt:
		win = (WindowPtr)event->message;
		if (win == (WindowPtr)dlg)
			break;
		f = focusable_find(win);
		GetPort(&old_port);
		SetPort(win);
		if (event->what == updateEvt)
			BeginUpdate(win);
		if (f && f->update)
			f->update(f, event);
		if (event->what == updateEvt)
			EndUpdate(win);
		SetPort(old_port);
		event->what = nullEvent;
		break;
	case keyDown:
	case autoKey:
		key = event->message & charCodeMask;
		if (key != 13 && key != 3)
			break;
		def = ((DialogPeek)dlg)->aDefItem;
		GetDItem(dlg, def, &itype, (Handle *)&ihandle, &irect);
		HiliteControl(ihandle, inButton);
		Delay(8, &t);
		HiliteControl(ihandle, 0);
		*hit = def;
		return true;
	}
	return false;
}

/* a certificate question in MacIRC's own, larger alert; true for "yes" */
static bool
irc_tls_ask(bool changed, const char *text)
{
	Str255 msg;
	size_t len = strlen(text);
	short hit;
	ModalFilterUPP filter;

	if (len > 255)
		len = 255;
	msg[0] = len;
	memcpy(msg + 1, text, len);
	ParamText(msg, "\p", "\p", "\p");
	/* MacIRC: a Return typed just before the alert opened doesn't answer it */
	FlushEvents(keyDownMask | autoKeyMask, 0);
	filter = NewModalFilterUPP(irc_tls_filter);
	if (changed)
		hit = CautionAlert(301, filter);
	else
		hit = NoteAlert(300, filter);
	DisposeModalFilterUPP(filter);
	if (changed)
		return hit == 2;        /* "Connect Anyway" */
	return hit == 1;                /* "Yes" */
}

/* MacIRC: is Mac#IRC the front application? An alert from an application
   in the background opens behind the front one's windows, where no one sees
   it, and Mac#IRC would wait there for an answer */
static bool
irc_in_front(void)
{
	ProcessSerialNumber front, us;
	Boolean same;

	/* (GetFrontProcess names Mac#IRC as soon as its window is clicked;
	   its windows come forward before the resume event) */
	if (!macirc_resumed)
		return false;
	if (GetFrontProcess(&front) != noErr ||
	  GetCurrentProcess(&us) != noErr ||
	  SameProcess(&front, &us, &same) != noErr)
		return true;
	return same;
}

/* MacIRC: while a certificate question waits for Mac#IRC to be in front,
   the Notification Manager tells the user: a note, a beep, and Mac#IRC's
   icon in the menu bar */
static NMRec irc_tls_nm;
static Str255 irc_tls_nm_text;

static void
irc_tls_notify(const char *host)
{
	char text[256];
	size_t len;

	if (irc_tls_nm.qType)
		return;                 /* already showing */
	snprintf(text, sizeof(text), "Mac#IRC has a question about the "
	  "certificate %.64s sent. Switch to Mac#IRC to answer it.", host);
	len = strlen(text);
	irc_tls_nm_text[0] = len;
	memcpy(irc_tls_nm_text + 1, text, len);
	memset(&irc_tls_nm, 0, sizeof(irc_tls_nm));
	irc_tls_nm.qType = nmType;
	irc_tls_nm.nmMark = 1;
	irc_tls_nm.nmIcon = GetResource('SICN', NOTIFICATION_ICON_ID);
	irc_tls_nm.nmSound = (Handle)-1;
	irc_tls_nm.nmStr = irc_tls_nm_text;
	if (NMInstall(&irc_tls_nm) != noErr)
		irc_tls_nm.qType = 0;
}

/* removes the note once no connection has a question waiting for Mac#IRC
   to come to the front */
static void
irc_tls_notify_done(void)
{
	struct irc_connection *c;

	SLIST_FOREACH(c, &irc_connections_list, list) {
		if (c->tls_told)
			return;
	}
	if (irc_tls_nm.qType)
		NMRemove(&irc_tls_nm);
	irc_tls_nm.qType = 0;
}

/* MacIRC: are Mac#IRC's windows still catching up after it came to the
   front? (Updates and activates, and the resume event that comes before
   them.) The question waits for them, for up to TLS_REDRAW_WAIT: an alert
   keeps the windows behind it from redrawing, and the fingerprint is in
   one of them */
#define TLS_REDRAW_WAIT	120	/* ticks */

static bool
irc_tls_redrawing(struct irc_connection *conn)
{
	EventRecord ev;

	if (conn->tls_front_at == 0)
		conn->tls_front_at = TickCount() | 1;
	if (TickCount() - conn->tls_front_at >= TLS_REDRAW_WAIT)
		return false;
	return EventAvail(updateMask | activMask | osMask, &ev);
}

/* the handshake is done: check the certificate against the known servers.
   1: trusted; 0: not trusted; -1 (MacIRC): Mac#IRC isn't the front
   application, so the question waits until it is */
static short
irc_tls_check_pin(struct irc_connection *conn)
{
	unsigned char fp[32];
	char hex[65], old_hex[65], issuer[160], old_issuer[160];
	char *pins, *npins;
	short result;
	bool ok = true;

	if (tls_fingerprint(conn->tls, fp) != 0) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* The server sent no certificate$0");
		return 0;
	}
	pin_hex(fp, hex);
	tls_issuer(conn->tls, issuer, sizeof(issuer));
	pins = irc_pins_load();
	result = pin_check(pins, conn->hostname, conn->port, hex, old_hex,
	  sizeof(old_hex), old_issuer, sizeof(old_issuer));

	/* the window says what came, once (MacIRC: not again when a question
	   that waited is asked) */
	if (!conn->tls_waiting) {
		if (result == PIN_NEW)
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 First connection to %s: certificate %.32s... issued "
			  "by %s", conn->hostname, hex, issuer);
		else if (result == PIN_CHANGED)
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* %s sent a certificate not seen before$0 (last "
			  "one %.32s..., issuer %s; this one %.32s..., issuer %s)",
			  conn->hostname,
			  old_hex, old_issuer, hex, issuer);
	}

	/* MacIRC: in the background, the question waits for Mac#IRC to come
	   to the front; in front, for its windows to redraw */
	if (result != PIN_MATCH) {
		if (!irc_in_front()) {
			if (!conn->tls_told) {
				chatter_printf(conn->chatter, conn, NULL,
				  "$B***$0 Switch to Mac#IRC to answer the question "
				  "about this certificate");
				conn->tls_told = true;
				irc_tls_notify(conn->hostname);
			}
			conn->tls_waiting = true;
			conn->tls_front_at = 0;
			if (pins != NULL)
				xfree(&pins);
			return -1;
		}
		if (irc_tls_redrawing(conn)) {
			conn->tls_waiting = true;
			if (pins != NULL)
				xfree(&pins);
			return -1;
		}
		/* the question says the fingerprint is in the window: bring the
		   window forward, and let it redraw */
		if (!conn->tls_raised && conn->chatter &&
		  FrontWindow() != conn->chatter->win) {
			conn->tls_raised = true;
			focusable_show(conn->chatter->focusable);
			SelectWindow(conn->chatter->win);
			conn->tls_waiting = true;
			conn->tls_front_at = TickCount() | 1;
			if (pins != NULL)
				xfree(&pins);
			return -1;
		}
	}
	conn->tls_waiting = false;
	conn->tls_front_at = 0;
	conn->tls_raised = false;
	if (conn->tls_told) {
		conn->tls_told = false;
		irc_tls_notify_done();
	}

	if (result == PIN_NEW) {
		char q[256];
		snprintf(q, sizeof(q), "First secure connection to %s.\r\r"
		  "Certificate issued by %s. (Its fingerprint is in the "
		  "window.)\r\rTrust this server from now on?",
		  conn->hostname, issuer);
		ok = irc_tls_ask(false, q);
	} else if (result == PIN_CHANGED) {
		char q[256];
		/* (an alert's text stops at 255 characters) */
		snprintf(q, sizeof(q), "%.32s sent a certificate not "
		  "seen before.\r\rUsually it's another of its servers "
		  "or a renewal (issuer %.32s, was %.32s), but it could "
		  "be someone pretending to be the server.",
		  conn->hostname, issuer, old_issuer);
		ok = irc_tls_ask(true, q);
	}

	if (ok && result != PIN_MATCH) {
		npins = pin_set(pins, conn->hostname, conn->port, hex, issuer);
		if (npins != NULL) {
			irc_pins_save(npins);
			free(npins);
		}
	}
	if (pins != NULL)
		xfree(&pins);
	return ok ? 1 : 0;
}

/* called from irc_process while the handshake runs: a few steps at a time,
   so the windows keep working */
#define TLS_GIVE_UP	(120 * 60L)	/* ticks: a 68030 needs a while */

static void
irc_tls_continue(struct irc_connection *conn)
{
	char err[120];
	short i, r = 0;

	if (conn->tls_waiting) {
		/* MacIRC: the handshake is done; the certificate question waits
		   for Mac#IRC to come to the front (the note is up), or for its
		   windows to redraw */
		if (irc_in_front()) {
			if (conn->tls_front_at && irc_tls_redrawing(conn))
				return;
		} else if (conn->tls_told)
			return;
	} else {
		for (i = 0; i < 4; i++) {
			r = tls_step(conn->tls);
			if (r != 0)
				break;
		}
		if (r == 0) {
			/* MacIRC: a server that isn't answering (a plain one, say,
			   on a port for plain connections) */
			if (TickCount() - conn->tls_start > TLS_GIVE_UP) {
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*!* No secure connection after %d seconds; is "
				  "port %u for secure connections?$0",
				  TLS_GIVE_UP / 60, (unsigned int)conn->port);
				conn->user_quit = true;	/* trying again won't help */
				conn->state = IRC_STATE_DEAD;
			}
			return;
		}
		if (r < 0) {
			tls_error_text(r, err, sizeof(err));
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* TLS handshake failed: %s$0", err);
			conn->state = IRC_STATE_DEAD;
			return;
		}
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Secure connection: %s (%lu seconds)",
		  tls_cipher(conn->tls), (TickCount() - conn->tls_start) / 60);
	}
	r = irc_tls_check_pin(conn);
	if (r < 0) {
		conn->chatter->need_tab_bar_redraw = true;
		return;                 /* asked when Mac#IRC is in front */
	}
	if (r == 0) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* Certificate not trusted; disconnected$0");
		conn->user_quit = true;	/* MacIRC: not again by itself */
		conn->state = IRC_STATE_DEAD;
		return;
	}
	conn->state = IRC_STATE_UNREGISTERED;
}

/* MacIRC: the TCP connection is open: log in, or start TLS first */
static void
irc_connected(struct irc_connection *conn)
{
	char ip_str[] = "255.255.255.255";

	long2ip(conn->ip, ip_str);
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0 Connected to $B%s$0 (%s) port $B%d$0", conn->hostname,
	  ip_str, conn->port);
	
	conn->state = IRC_STATE_UNREGISTERED;

	if (conn->use_tls) {
		short r;
		if (!irc_tls_cpu_ok()) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Secure connections need a 68020 or later$0");
			conn->state = IRC_STATE_DEAD;
			return;
		}
		conn->tls = xmalloczero(sizeof(struct irc_tls));
		if (conn->tls == NULL ||
		  (r = tls_begin(conn->tls, conn->hostname, TLS_KX_AUTO,
		  irc_tls_send, irc_tls_recv, conn)) != 0) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Couldn't start TLS$0");
			conn->state = IRC_STATE_DEAD;
			return;
		}
		conn->tls_start = TickCount();
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Starting a secure connection (%s key exchange)...",
		  conn->tls->kx == TLS_KX_RSA ? "RSA" : "ECDHE");
		conn->state = IRC_STATE_TLS_HANDSHAKE;
	}
	dlog("irc_connect: connected");
}

/* MacIRC: starts the TCP open without waiting for it */
static void
irc_open(struct irc_connection *conn)
{
	char ip_str[] = "255.255.255.255";
	ip_addr local_ip = 0;
	ip_port local_port = 0;
	short err;

	long2ip(conn->ip, ip_str);
	dlog("irc_connect: %s, opening", ip_str);
	conn->state = IRC_STATE_CONNECTING;
	conn->connect_start = TickCount();
	if ((err = _TCPActiveOpen(&conn->send_pb, conn->stream, conn->ip,
	  conn->port, &local_ip, &local_port, NULL, NULL, true)) != noErr) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* Failed connecting to %s (%s) port %d: %d$0",
		  conn->hostname, ip_str, conn->port, err);
		conn->state = IRC_STATE_DEAD;
	}
}

#define IRC_CONNECT_TIMEOUT	(30 * 60L)	/* ticks */

/* MacIRC: polled while looking up the server and connecting to it */
static void
irc_connect_poll(struct irc_connection *conn)
{
	char ip_str[] = "255.255.255.255";
	unsigned long ip;
	short r;
	OSErr err;

	if (conn->state == IRC_STATE_RESOLVING) {
		r = DNSLookupPoll(conn->dns, &ip, &err);
		if (r > 0)
			return;
		conn->dns = NULL;
		if (r < 0) {
			if (err == DNS_ERR_TIMEOUT)
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*!* Couldn't resolve host %s (no answer)$0",
				  conn->hostname);
			else
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*!* Couldn't resolve host %s (%d)$0",
				  conn->hostname, err);
			conn->state = IRC_STATE_DEAD;
			return;
		}
		conn->ip = ip;
		irc_open(conn);
		return;
	}

	r = conn->send_pb.ioResult;
	if (r > 0 && TickCount() - conn->connect_start < IRC_CONNECT_TIMEOUT)
		return;			/* still opening */
	if (r != noErr) {
		/* DEAD closes the stream, which also ends an open still going */
		long2ip(conn->ip, ip_str);
		if (r > 0)
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Failed connecting to %s (%s) port %d: no answer$0",
			  conn->hostname, ip_str, conn->port);
		else
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Failed connecting to %s (%s) port %d: %d$0",
			  conn->hostname, ip_str, conn->port, r);
		conn->state = IRC_STATE_DEAD;
		return;
	}
	irc_connected(conn);
}

/* MacIRC: is this /disconnect (or /disco, /discon)? */
static bool
irc_is_disconnect(const char *str)
{
	static const char *names[] = { "/disco", "/discon", "/disconnect" };
	size_t n, i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		n = strlen(names[i]);
		if (strncasecmp(str, names[i], n) == 0 &&
		  (str[n] == '\0' || str[n] == ' '))
			return true;
	}
	return false;
}

struct irc_connection *
irc_connect(struct chatter *chatter, const char *server,
  const unsigned short port, const char *password, const char *nick,
  const char *ident, const char *realname, bool hide_motd,
  const char *channel, bool tls)
{
	struct irc_connection *conn;
	ip_addr ip;
	size_t len;
	short err;
	
	if ((err = _TCPInit()) != 0)
		panic("TCPInit failed (%d)", err);
		
	conn = xmalloczero(sizeof(struct irc_connection));
	if (conn == NULL)
		goto conn_fail;
	SLIST_APPEND(&irc_connections_list, conn, irc_connection, list);
	SLIST_INIT(&conn->channels_list);
	conn->chatter = chatter;
	conn->state = IRC_STATE_DISCONNECTED;
	/* MacIRC: RFC 1459's, until the server says otherwise (005) */
	strlcpy(conn->prefix_modes, "ov", sizeof(conn->prefix_modes));
	strlcpy(conn->prefix_chars, "@+", sizeof(conn->prefix_chars));
	strlcpy(conn->chantypes, "#&", sizeof(conn->chantypes));
	strlcpy(conn->chanmodes, "beI,k,l,imnpst", sizeof(conn->chanmodes));
	conn->hostname = xstrdup(server);
	if (conn->hostname == NULL)
		goto conn_fail;
	conn->port = port;
	if (password && password[0]) {
		conn->password = xstrdup(password);
		if (conn->password == NULL)
			goto conn_fail;
	}

	conn->nick_len = strlen(nick);
	conn->nick = xstrdup(nick);
	if (conn->nick == NULL)
		goto conn_fail;
	conn->ident = xstrdup(ident);
	if (conn->ident == NULL)
		goto conn_fail;
	conn->realname = xstrdup(realname);
	if (conn->realname == NULL)
		goto conn_fail;
	conn->hide_motd = hide_motd;
	conn->use_tls = tls;
	if (channel && channel[0]) {
		conn->channel_autojoin = xstrdup(channel);
		if (conn->channel_autojoin == NULL)
			goto conn_fail;
	}
	
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0 Connecting to $B%s$0 port $B%d$0...", conn->hostname,
	  conn->port);
	
	if ((err = _TCPCreate(&conn->send_pb, &conn->stream, (Ptr)conn->tcp_buf,
	  sizeof(conn->tcp_buf), NULL, NULL, NULL, false)) != noErr) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* TCPCreate failed: %d$0", err);
		return conn;
	}
	
	/* MacIRC: the lookup and the TCP open go on in the background, and
	   irc_process() moves the connection along */
	if ((ip = ip2long(conn->hostname)) != 0) {
		conn->ip = ip;
		irc_open(conn);
	} else if ((conn->dns = DNSLookupStart(conn->hostname, &err)) != NULL) {
		dlog("irc_connect: resolving %s", conn->hostname);
		conn->state = IRC_STATE_RESOLVING;
	} else {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* Couldn't resolve host %s (%d)$0", conn->hostname, err);
		conn->state = IRC_STATE_DEAD;
	}

	return conn;
	
conn_fail:
	warn("Out of memory for new connection");
	if (conn != NULL)
		irc_dealloc_connection(conn);
	return NULL;
}

void
irc_close_connection(struct irc_connection *conn)
{
	conn->tls_waiting = false;	/* MacIRC: no certificate question now */
	if (conn->tls_told) {
		conn->tls_told = false;
		irc_tls_notify_done();
	}

	if (conn->dns != NULL) {		/* MacIRC: stop a lookup */
		DNSLookupCancel(conn->dns);
		conn->dns = NULL;
	}

	if (conn->state == IRC_STATE_CONNECTED)
		irc_quit_with_message(conn, NULL);

	if (conn->tls != NULL) {
		tls_end(conn->tls, conn->state >= IRC_STATE_UNREGISTERED);
		xfree(&conn->tls);
	}

	if (conn->stream) {
		_TCPAbort(&conn->close_pb, conn->stream, NULL, NULL, false);
		_TCPRelease(&conn->close_pb, conn->stream, NULL, NULL, false);
		conn->stream = 0;
	}
	
	conn->state = IRC_STATE_DISCONNECTED;
}

void
irc_dealloc_connection(struct irc_connection *conn)
{
	struct irc_connection *tconn;
	short n;
	
	irc_close_connection(conn);
	irc_sendq_clear(conn);		/* MacIRC */
	
	while (!SLIST_EMPTY(&conn->channels_list))
		irc_dealloc_channel(SLIST_FIRST(&conn->channels_list));
	
	if (conn->hostname != NULL)
		xfree(&conn->hostname);
	if (conn->password != NULL)
		xfree(&conn->password);
	if (conn->nick != NULL)
		xfree(&conn->nick);
	if (conn->ident != NULL)
		xfree(&conn->ident);
	if (conn->realname != NULL)
		xfree(&conn->realname);
	if (conn->channel_autojoin != NULL)
		xfree(&conn->channel_autojoin);

	SLIST_REMOVE(&irc_connections_list, conn, irc_connection, list);

	xfree(&conn);
}

void
irc_process(struct irc_connection *conn)
{
	if (conn->state >= IRC_STATE_UNREGISTERED) {
		irc_send_queued(conn);	/* MacIRC */
		irc_recv(conn);
	}
	
	switch (conn->state) {
	case IRC_STATE_DISCONNECTED:
		/* MacIRC: time to try again? */
		if (conn->reconnect_at && TickCount() >= conn->reconnect_at) {
			char cmd[] = "/reconnect";
			conn->reconnect_at = 0;
			conn->reconnects++;
			irc_process_input(conn, NULL, NULL, cmd);
			return;		/* conn may be gone: it was replaced */
		}
		break;
	case IRC_STATE_DEAD:
		irc_close_connection(conn);
		irc_schedule_reconnect(conn);	/* MacIRC */
		break;
	case IRC_STATE_RESOLVING:	/* MacIRC */
	case IRC_STATE_CONNECTING:
		irc_connect_poll(conn);
		break;
	case IRC_STATE_TLS_HANDSHAKE:
		irc_tls_continue(conn);
		break;
	case IRC_STATE_UNREGISTERED:
		irc_register(conn);
		break;
	case IRC_STATE_CONNECTED:
		irc_notify_poll(conn);		/* MacIRC */
		irc_process_server(conn);
		break;
	}
}

/* MacIRC: after a drop (not a /disconnect or quitting), connects again
   after a while: 10 seconds, then 30, 1, 2 and 5 minutes */
static void
irc_schedule_reconnect(struct irc_connection *conn)
{
	static const short delays[] = { 10, 30, 60, 120, 300 };
	short secs;

	if (conn->user_quit || (settings.options & OPT_NO_RECONNECT))
		return;
	secs = delays[conn->reconnects < 5 ? conn->reconnects : 4];
	conn->reconnect_at = TickCount() + secs * 60L;
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0 Reconnecting in %d %s (/disconnect to stop)",
	  secs < 60 ? secs : secs / 60,
	  secs < 60 ? "seconds" : secs == 60 ? "minute" : "minutes");
}

/* ------------------------------------------------------------------ */
/* MacIRC: the notify list (Settings > Lists): MONITOR where the server */
/* has it, else asking with ISON once a minute                          */
/* ------------------------------------------------------------------ */

static void
irc_notify_start(struct irc_connection *conn)
{
	char nicks[LISTS_LEN], e[64];
	const char *p = lists_notify;

	conn->notify_online[0] = '\0';
	conn->ison_next = 0;
	if (!conn->has_monitor)
		return;			/* irc_notify_poll asks */
	nicks[0] = '\0';
	while ((p = lists_next(p, e, sizeof(e))) != NULL) {
		if (nicks[0])
			strlcat(nicks, ",", sizeof(nicks));
		strlcat(nicks, e, sizeof(nicks));
	}
	irc_printf(conn, "MONITOR C\r\n");
	if (nicks[0])
		irc_printf(conn, "MONITOR + %s\r\n", nicks);
}

static void
irc_notify_poll(struct irc_connection *conn)
{
	char nicks[LISTS_LEN], e[64];
	const char *p = lists_notify;

	/* (not before the server's welcome: it would refuse it) */
	if (!conn->did_autojoin || conn->has_monitor ||
	  lists_notify[0] == '\0' || TickCount() < conn->ison_next)
		return;
	conn->ison_next = TickCount() + 60 * 60L;
	nicks[0] = '\0';
	while ((p = lists_next(p, e, sizeof(e))) != NULL) {
		if (nicks[0])
			strlcat(nicks, " ", sizeof(nicks));
		strlcat(nicks, e, sizeof(nicks));
	}
	conn->ison_pending++;
	irc_printf(conn, "ISON %s\r\n", nicks);
}

/* an ISON reply to our asking: who came, who went */
static void
irc_notify_ison(struct irc_connection *conn, const char *online)
{
	char e[64];
	const char *p;

	conn->ison_pending--;
	for (p = online; (p = lists_next(p, e, sizeof(e))) != NULL; )
		if (!lists_contains(conn->notify_online, e)) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 $B%s$0 is on IRC", e);
			if (conn->chatter->focusable)
				notify(conn->chatter->focusable, NULL, NULL);
		}
	for (p = conn->notify_online; (p = lists_next(p, e, sizeof(e))); )
		if (!lists_contains(online, e))
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 $B%s$0 has left IRC", e);
	strlcpy(conn->notify_online, online, sizeof(conn->notify_online));
}

/* the notify list changed: every connection watches the new one */
void
irc_notify_changed(void)
{
	struct irc_connection *conn;

	SLIST_FOREACH(conn, &irc_connections_list, list)
		if (conn->state == IRC_STATE_CONNECTED)
			irc_notify_start(conn);
}

short
irc_recv(struct irc_connection *conn)
{
	unsigned short rlen;
	short error, rerror, n;

	if (conn->state < IRC_STATE_UNREGISTERED)
		return 0;

	if (conn->tls != NULL) {
		/* MacIRC: decrypted bytes from TLS */
		short got = 0, r;
		while (conn->ibuflen < sizeof(conn->ibuf)) {
			r = tls_read(conn->tls,
			  (unsigned char *)conn->ibuf + conn->ibuflen,
			  sizeof(conn->ibuf) - conn->ibuflen);
			if (r == 0)
				break;
			if (r < 0) {
				while (irc_process_server(conn))
					SystemTask();
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*!* Connection closed$0");
				conn->state = IRC_STATE_DEAD;
				return -1;
			}
			conn->ibuflen += r;
			got += r;
		}
		return got;
	}
		
	error = _TCPStatus(&conn->rcv_pb, conn->stream, &conn->status_pb, NULL,
	  NULL, false);

	if (conn->status_pb.amtUnreadData > 0 &&
	  conn->ibuflen < sizeof(conn->ibuf)) {
		rlen = conn->status_pb.amtUnreadData;
		if (conn->ibuflen + rlen > sizeof(conn->ibuf))
			rlen = sizeof(conn->ibuf) - conn->ibuflen;
	
		rerror = _TCPRcv(&conn->rcv_pb, conn->stream,
		  (Ptr)(conn->ibuf + conn->ibuflen), &rlen, NULL, NULL, false);
		if (rerror) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* TCPRecv failed (%d), disconnecting$0", error);
			conn->state = IRC_STATE_DEAD;
			return -1;
		}
		
		conn->ibuflen += rlen;
	}

	if (error ||
	  conn->status_pb.connectionState != ConnectionStateEstablished) {
		/* let already-consumed buffer finish processing */
		while (irc_process_server(conn))
			SystemTask();
		if (error)
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* TCPStatus failed: %d$0",
			  error);
		else
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Connection closed$0");
		conn->state = IRC_STATE_DEAD;
		return -1;
	}

	return rlen;
}

size_t
irc_send(struct irc_connection *conn, char *line, size_t size)
{
	short error;
	
	if (size > sizeof(conn->obuf))
		panic("irc_send: too much data (%lu)", size);

	if (conn->state < IRC_STATE_UNREGISTERED)
		return 0;

	if (conn->tls != NULL) {
		/* MacIRC: encrypt and send through TLS */
		if (tls_write(conn->tls, (unsigned char *)line, size,
		  irc_tls_idle) < 0) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Sending failed, disconnecting$0");
			conn->state = IRC_STATE_DEAD;
			return 0;
		}
		return size;
	}

	while (!IRC_CAN_SEND(conn))
		SystemTask();

	if (conn->send_pb.ioResult < 0) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* TCPSend failed (%d), disconnecting$0",
		  conn->send_pb.ioResult);
		conn->state = IRC_STATE_DEAD;
		return 0;
	}

	memcpy(&conn->obuf, line, size);
	
	/*
	 * _TCPSend only knows how many wds pointers were passed in when it
	 * reads the next one and its pointer is zero (or size is zero?), so
	 * even though we're only sending one wds, memory after wds[0]
	 * has to be zeroed out.
	 */
	memset(&conn->wds, 0, sizeof(conn->wds));
	conn->wds[0].ptr = (Ptr)&conn->obuf;
	conn->wds[0].length = size;

	error = _TCPSend(&conn->send_pb, conn->stream, conn->wds, NULL, NULL,
	  true);
	if (error) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!* TCPSend failed (%d), disconnecting$0", error);
		conn->state = IRC_STATE_DEAD;
		return 0;
	}
	
	return size;
}

/* ------------------------------------------------------------------ */
/* MacIRC: pacing what's sent, as servers disconnect clients that send  */
/* too fast ("Excess Flood"): each line costs 2 seconds, and the client */
/* may be up to 10 seconds ahead; the rest waits its turn               */
/* ------------------------------------------------------------------ */

#define PACE_LINE	(2 * 60)	/* ticks a line costs */
#define PACE_AHEAD	(10 * 60)	/* how far ahead sending may get */

/* can a line go now (and if so, count it)? */
static bool
irc_pace_ok(struct irc_connection *conn)
{
	unsigned long now = TickCount();

	if (conn->send_clock < now)
		conn->send_clock = now;
	if (conn->send_clock - now >= PACE_AHEAD)
		return false;
	conn->send_clock += PACE_LINE;
	return true;
}

static void
irc_send_paced(struct irc_connection *conn, char *line, size_t len)
{
	short slot;
	char *copy;

	/* answering a PING, and saying goodbye, can't wait */
	if (strncmp(line, "PONG", 4) == 0 || strncmp(line, "QUIT", 4) == 0) {
		irc_send(conn, line, len);
		return;
	}
	if (conn->sendq_count == 0 && irc_pace_ok(conn)) {
		irc_send(conn, line, len);
		return;
	}
	if (conn->sendq_count == IRC_SENDQ_MAX) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!*$0 Too much waiting to be sent; a line was dropped");
		return;
	}
	copy = xmalloc(len);
	if (copy == NULL)
		return;
	memcpy(copy, line, len);
	slot = (conn->sendq_head + conn->sendq_count) % IRC_SENDQ_MAX;
	conn->sendq[slot] = copy;
	conn->sendq_len[slot] = len;
	conn->sendq_count++;
}

/* sends what's waiting, as fast as allowed */
static void
irc_send_queued(struct irc_connection *conn)
{
	short slot;

	while (conn->sendq_count && conn->state >= IRC_STATE_UNREGISTERED &&
	  irc_pace_ok(conn)) {
		slot = conn->sendq_head;
		irc_send(conn, conn->sendq[slot], conn->sendq_len[slot]);
		xfree(&conn->sendq[slot]);
		conn->sendq_head = (slot + 1) % IRC_SENDQ_MAX;
		conn->sendq_count--;
	}
}

static void
irc_sendq_clear(struct irc_connection *conn)
{
	while (conn->sendq_count) {
		xfree(&conn->sendq[conn->sendq_head]);
		conn->sendq_head = (conn->sendq_head + 1) % IRC_SENDQ_MAX;
		conn->sendq_count--;
	}
}

size_t
irc_printf(struct irc_connection *conn, const char *format, ...)
{
	static char buf[512];
	va_list argptr;
	size_t len = 0;

	va_start(argptr, format);
	len = vsnprintf(buf, sizeof(buf), format, argptr);
	va_end(argptr);
	
	if (len > sizeof(buf)) {
		warn("irc_printf overflow!");
		len = sizeof(buf);
		buf[len - 1] = '\0';
	}
	
	dlog_irc(conn->hostname, true, buf, len);	/* MacIRC */
	{
		/* MacIRC: what's typed is Mac Roman; IRC today is UTF-8 */
		size_t i;
		char *u = NULL;
		for (i = 0; i < len && (unsigned char)buf[i] < 0x80; i++)
			;
		if (i < len && (len = macroman_to_utf8_string(buf, len, &u)) &&
		  u != NULL) {
			irc_send_paced(conn, u, len);
			xfree(&u);
			return len;
		}
	}
	irc_send_paced(conn, buf, len);
	
	return len;
}

struct irc_user *
irc_parse_user(char *str)
{
	static struct irc_user parsed_user;
	short ret;
	
	memset(&parsed_user, 0, sizeof(parsed_user));
	ret = sscanf(str, "%[^!]!%[^@]@%s", &parsed_user.nick,
	  &parsed_user.username, &parsed_user.hostname);
	if (ret != 3) {
		/* probably just a hostname */
		strlcpy(parsed_user.nick, str, sizeof(parsed_user.nick));
		strlcpy(parsed_user.username, str, sizeof(parsed_user.username));
		strlcpy(parsed_user.hostname, str, sizeof(parsed_user.hostname));
	}
	return &parsed_user;
}

char *
irc_get_line(struct irc_connection *conn, size_t *retsize)
{
	size_t n;
	
	if (conn->ibuflen == 0) {
		if (retsize != NULL)
			*retsize = 0;
		return NULL;
	}
	
	for (n = 0; n < conn->ibuflen - 1; n++) {
		if (conn->ibuf[n] != '\r')
			continue;
		if (conn->ibuf[n + 1] != '\n')
			continue;
		
		if (conn->flushing_ibuf) {
			conn->flushing_ibuf = false;
			conn->line[0] = '\0';
		} else if (n + 1 > sizeof(conn->line) - 1) {
			/*
			 * Line is too long to process but we can't take part of it,
			 * so bail on it and hope it wasn't something important :(
			 */
			chatter_printf(conn->chatter, NULL, NULL,
			  "*!* Line too long to process");
			conn->line[0] = '\0';
		} else {
			memcpy(conn->line, conn->ibuf, n + 1);
			conn->line[n] = '\0';
			if (retsize != NULL)
				*retsize = n + 1;
		}
		
		if (n == conn->ibuflen - 2) {
			conn->ibuflen = 0;
		} else {
			conn->ibuflen -= n + 2;
			if (conn->ibuflen < 0)
				panic("irc_get_line: bogus ibuflen %d", conn->ibuflen);
			memmove(conn->ibuf, conn->ibuf + n + 2, conn->ibuflen);
		}
		return conn->line;
	}
	
	if (n >= sizeof(conn->ibuf) - 1) {
		/*
		 * ibuf is full with no newline but we can't empty the buffer and
		 * start the next iteration in the middle of this line, so
		 * consider ibuf bogus until we see a newline.
		 */
		conn->flushing_ibuf = true;
		conn->ibuflen = 0;
		chatter_printf(conn->chatter, NULL, NULL,
		  "*!* ibuf with no newline, flushing");
	}
	
	return NULL;
}

struct irc_channel *
irc_find_channel(struct irc_connection *conn, char *channame)
{
	struct irc_channel *channel;
	
	if (channame == NULL || channame[0] == '\0')
		return NULL;
	
	SLIST_FOREACH(channel, &conn->channels_list, list) {
		if (strcasecmp(channel->name, channame) == 0)
			return channel;
	}
	
	return NULL;
}

void
irc_register(struct irc_connection *conn)
{
	size_t len;
	
	if (conn->state == IRC_STATE_CONNECTED)
		return;
		
	/* MacIRC: an account login (SASL) first, if there's one for this
	   server: the server waits for CAP END before finishing */
	{
		struct sasl_entry *sasl = settings_find_sasl(conn->hostname, conn->port);
		conn->sasl_state = SASL_NONE;
		conn->sasl_offered = false;
		if (sasl && settings_pw(sasl->password)[0]) {
			len = snprintf(conn->line, sizeof(conn->line),
			  "CAP LS 302\r\n");
			irc_send(conn, conn->line, len);
			conn->sasl_state = SASL_CAP_LS;
			/* the account's name as the nick here: on most networks
			   it's the account's own nick */
			if (strcasecmp(conn->nick, sasl->account) != 0) {
				char *nick = xstrdup(sasl->account);
				if (nick) {
					xfree(&conn->nick);
					conn->nick = nick;
					chatter_update_titlebar(conn->chatter);
				}
			}
		}
	}

	if (conn->password && conn->password[0]) {
		len = snprintf(conn->line, sizeof(conn->line),
		  "PASS %s\r\n", conn->password);
		irc_send(conn, conn->line, len);
	}
	
	len = snprintf(conn->line, sizeof(conn->line),
	  "NICK %s\r\n", conn->nick);
	irc_send(conn, conn->line, len);
	
	len = snprintf(conn->line, sizeof(conn->line),
	  "USER %s 0 * :%s\r\n", conn->ident, conn->realname);
	irc_send(conn, conn->line, len);

	if (conn->state == IRC_STATE_UNREGISTERED)
		conn->state = IRC_STATE_CONNECTED;
}

bool
irc_process_server(struct irc_connection *conn)
{
	struct irc_msg msg;
	struct irc_user *user;
	struct irc_channel *channel;
	struct chatter_tab *tab;
	char *line, *word;
	size_t size, n, lastbreak;
	short curarg;
	
	line = irc_get_line(conn, &size);
	if (size == 0 || line == NULL)
		return false;
	dlog_irc(conn->hostname, false, line, size);	/* MacIRC */
	
	memset(&msg, 0, sizeof(msg));
		
	word = strsep(&line, " ");
	if (word == NULL)
		/* server sent us a blank line? */
		return false;
		
	/* extract source before command */
	if (word[0] == ':') {
		/* ":server.name 001 jcs :Hi" -> msg.source=server.name */
		strlcpy(msg.source, word + 1, sizeof(msg.source));
		word = strsep(&line, " ");
	}
	
	/* code or a command name */
	if (isdigit(word[0]) && isdigit(word[1]) && isdigit(word[2]))
		/* ":server.name 001 jcs :Hi" -> msg.code=1 */
		msg.code = atoi(word);
	else
		/* "PING :server.name" -> msg.cmd=PING */
		/* ":jcs!~jcs@jcs JOIN #wallops" -> msg.cmd=JOIN */
		strlcpy(msg.cmd, word, sizeof(msg.cmd));

	/* parameters, put into args until we see one starting with : */
	curarg = 0;
	while (line != NULL && line[0] != '\0') {
		if (line[0] == ':') {
			strlcpy(msg.msg, line + 1, sizeof(msg.msg));
			
			/* some irc servers put the first arg as the message */
			if (curarg == 0)
				strlcpy(msg.arg[0], line + 1, sizeof(msg.arg[0]));
			break;
		}
		
		word = strsep(&line, " ");
		if (word == NULL) {
			strlcpy(msg.msg, line, sizeof(msg.msg));
			break;
		}
		
		strlcpy(msg.arg[curarg], word, sizeof(msg.arg[curarg]));
		curarg++;
		
		if (curarg >= IRC_MSG_MAX_ARGS) {
			/* just stick the rest in msg */
			strlcpy(msg.msg, line, sizeof(msg.msg));
			break;
		}
	}

	if (msg.cmd[0]) {
		/* this one will fire most often, keep at the top */
		if (strcmp(msg.cmd, "PRIVMSG") == 0) {
			user = irc_parse_user(msg.source);
			size = strlen(msg.msg);
			/* MacIRC: Settings > Lists, /ignore */
			if (lists_ignored(user->nick, user->username, user->hostname))
				return true;

			if (msg.msg[0] == '\1' && msg.msg[size - 1] == '\1') {
				/* CTCP or a /me action */
				msg.msg[size - 1] = '\0';
				if (strncmp(msg.msg + 1, "ACTION", 6) == 0) {
					chatter_printf(conn->chatter, conn, msg.arg[0],
					  "%s* $k%s$c$/ %s",
					  strcmp(msg.arg[0], conn->nick) == 0 ? "$p" : "$m",
					  user->nick, msg.msg + 8);
				} else if (strcmp(msg.arg[0], conn->nick) == 0 &&
				  strncmp(msg.msg + 1, "DCC ", 4) == 0) {
					/* MacIRC: a DCC offer (dcc.c) */
					dcc_ctcp(conn, user->nick, msg.msg + 1);
				} else if (strcmp(msg.arg[0], conn->nick) == 0 &&
				  irc_ctcp_flooded(conn)) {
					/* MacIRC: too many requests; not answered */
				} else if (strncmp(msg.msg + 1, "VERSION", 7) == 0) {
					chatter_printf(conn->chatter, conn, msg.arg[0],
					  "$B*** %s ($0%s@%s$B)$0 requested CTCP $BVERSION$0 "
					  "from $B%s$0",
					  user->nick, user->username, user->hostname,
					  msg.arg[0]);
					
					/* only respond if it was sent directly to us
					   (and Settings > CTCP allows it) */
					if (strcmp(msg.arg[0], conn->nick) == 0 &&
					    settings.ctcp_version) {
						if (settings.version_reply[0])
							irc_printf(conn,
							  "NOTICE %s :\1VERSION %s\1\r\n",
							  user->nick, settings.version_reply);
						else
							irc_printf(conn,
							  "NOTICE %s :\1VERSION %s %s on a %s\1\r\n",
							  user->nick, PROGRAM_NAME,
							  get_version(false),
							  gestalt_machine_type());
					}
				} else if (strcmp(msg.arg[0], conn->nick) == 0 &&
				  ((strncmp(msg.msg + 1, "PING", 4) == 0 &&
				  settings.ctcp_ping) ||
				  (strncmp(msg.msg + 1, "TIME", 4) == 0 &&
				  settings.ctcp_time) ||
				  (strncmp(msg.msg + 1, "FINGER", 6) == 0 &&
				  settings.ctcp_finger) ||
				  (strncmp(msg.msg + 1, "CLIENTINFO", 10) == 0 &&
				  settings.ctcp_clientinfo))) {
					/* MacIRC: answer PING (echo it back), TIME,
					   FINGER and CLIENTINFO sent to us (each can be
					   turned off in Settings > CTCP) */
					char reply[200];
					if (msg.msg[1] == 'P')
						sounds_event(SND_PING);
					if (msg.msg[1] == 'C')
						strlcpy(reply, "CLIENTINFO ACTION "
						  "CLIENTINFO FINGER PING TIME VERSION",
						  sizeof(reply));
					else if (msg.msg[1] == 'P')
						strlcpy(reply, msg.msg + 1, sizeof(reply));
					else if (msg.msg[1] == 'T') {
						DateTimeRec dt;
						unsigned long now;
						GetDateTime(&now);
						SecondsToDate(now, &dt);
						snprintf(reply, sizeof(reply),
						  "TIME %04d-%02d-%02d %02d:%02d:%02d",
						  dt.year, dt.month, dt.day, dt.hour,
						  dt.minute, dt.second);
					} else
						snprintf(reply, sizeof(reply), "FINGER %s",
						  settings.finger[0] ? settings.finger :
						  settings.realname);
					irc_printf(conn, "NOTICE %s :\1%s\1\r\n",
					  user->nick, reply);
					chatter_printf(conn->chatter, conn, NULL,
					  "$B***$0 %s asked for CTCP $B%.*s$0",
					  user->nick, (int)strcspn(msg.msg + 1, " "),
					  msg.msg + 1);
				} else {
					chatter_printf(conn->chatter, conn, msg.arg[0],
					  "$B*** %s ($0%s@%s$B)$0 requested unknown CTCP "
					  "$B%s$0 from $B%s$0",
					  user->nick, user->username, user->hostname,
					  msg.msg + 1, msg.arg[0]);
				}
			} else if (strcmp(msg.arg[0], conn->nick) == 0) {
				/* message to us */
				if (chatter_find_tab(conn->chatter, conn, user->nick))
					/* query with this user open */
					chatter_printf(conn->chatter, conn, user->nick,
					  "$p<$k%s$c>$/ %s",
					  user->nick, msg.msg);
				else
					chatter_printf(conn->chatter, conn, user->nick,
					  "$p$B[$k%s$c($0%s@%s$B)]$0$/ %s",
					  user->nick, user->username, user->hostname, msg.msg);
				notify(conn->chatter->focusable, msg.msg,
				  "Private message from %s", user->nick);
				sounds_event(SND_PRIVMSG);
			} else {
				/* message to channel we're in */
				char *us;

				us = strcasestr(msg.msg, conn->nick);
				if (us != NULL && (us == msg.msg || us[-1] == ' ')) {
					if (us[conn->nick_len] == ' ' ||
 					  us[conn->nick_len] == ':' ||
					  us[conn->nick_len] == ',' ||
					  us[conn->nick_len] == '!' ||
					  us[conn->nick_len] == '?' ||
					  us[conn->nick_len] == '\0') {
						/* /^nick[ :,?!$]/ or / nick[ :,?!$]/ */
					} else
						us = NULL;
				} else
					us = NULL;
				/* MacIRC: Settings > Lists' highlight words */
				if (us == NULL && lists_highlighted(msg.msg))
					us = msg.msg;
				
				if (us) {
					/* mention to us, highlight */
					/* MacIRC: the line stands out: bold, in
					   the private-message colour */
					chatter_printf(conn->chatter, conn, msg.arg[0],
					  "$h<$U$k%s$0>$/ %s",
					  user->nick, msg.msg);
					notify(conn->chatter->focusable, msg.msg,
					  "Mention in %s by %s", msg.arg[0], user->nick);
					sounds_event(SND_MENTION);
				} else
					chatter_printf(conn->chatter, conn, msg.arg[0],
					  "$m<$k%s$c>$/ %s",
					  user->nick, msg.msg);
			}
			return true;
		}
		/* MacIRC: an account login (SASL) */
		if (strcmp(msg.cmd, "CAP") == 0) {
			irc_sasl_cap(conn, &msg);
			return true;
		}
		if (strcmp(msg.cmd, "AUTHENTICATE") == 0) {
			if (conn->sasl_state == SASL_AUTH &&
			  strcmp(msg.arg[0], "+") == 0)
				irc_sasl_send_login(conn);
			return true;
		}
		if (strcmp(msg.cmd, "PING") == 0) {
			irc_printf(conn, "PONG :%s\r\n", msg.msg);
			return true;
		}

		if (strcmp(msg.cmd, "ERROR") == 0) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B*!* Disconnected$0 from $B%s$0:$/ %s",
			  conn->hostname, msg.msg);
			conn->state = IRC_STATE_DEAD;
			return true;
		}
		if (strcmp(msg.cmd, "JOIN") == 0) {
			user = irc_parse_user(msg.source);
			if (strcmp(user->nick, conn->nick) == 0)
				channel = irc_create_channel(conn, msg.arg[0]);
			else {
				channel = irc_find_channel(conn, msg.arg[0]);
				if (channel)
					irc_add_nick_to_channel(channel, user->nick, 0, 0);
				sounds_event(SND_JOIN);
			}
			if (!(settings.ignores & IGNORE_JOINS))
				chatter_printf(channel ? channel->chatter :
				  conn->chatter, conn, msg.arg[0],
				  "$B*** %s ($0%s@%s$B)$0 has joined $B%s$0",
				  user->nick, user->username, user->hostname, msg.arg[0]);
			return true;
		}
		if (strcmp(msg.cmd, "KICK") == 0) {
			user = irc_parse_user(msg.source);
			sounds_event(SND_KICK);
			if ((channel = irc_find_channel(conn, msg.arg[0]))) {
				if (strcmp(msg.arg[1], conn->nick) == 0) {
					irc_dealloc_channel(channel);
					channel = NULL;
				} else
					irc_remove_nick_from_channel(channel, msg.arg[1]);
			}
			if (!(settings.ignores & IGNORE_QUITS))
				chatter_printf(conn->chatter, conn, msg.arg[0],
				  "$B*** %s$0 was kicked from $B%s$0 by $B%s$0:$/ %s",
				  msg.arg[0], msg.arg[1], user->nick, msg.msg);
			return true;
		}
		if (strcmp(msg.cmd, "KILL") == 0) {
			user = irc_parse_user(msg.source);
			if (strcmp(user->nick, conn->nick) == 0) {
				/* we died :( */
				warn("%s (%s@%s) has been killed: %s",
				  user->nick, user->username, user->hostname, msg.msg);
				conn->state = IRC_STATE_DEAD;
				return false;
			}
			SLIST_FOREACH(channel, &conn->channels_list, list) {
				if (!irc_nick_is_in_channel(channel, user->nick))
					continue;
				
				chatter_printf(conn->chatter, conn, channel->name,
				  "$B*** %s ($0%s@%s$B)$0 has been killed:$/ %s",
				  user->nick, user->username, user->hostname, msg.msg);
				irc_remove_nick_from_channel(channel, user->nick);
			}
			return true;
		}
		if (strcmp(msg.cmd, "MODE") == 0) {
			if (irc_is_channel(conn, msg.arg[0]))
				sounds_event(SND_MODE);
			if (strcmp(msg.arg[0], conn->nick) == 0)
				chatter_printf(conn->chatter, conn, NULL,
				  "$B***$0 Mode change ($B%s$0) for user $B%s$0",
				  msg.msg, msg.arg[0]);
			else {
				user = irc_parse_user(msg.source);
				channel = irc_find_channel(conn, msg.arg[0]);
				/* concatenate nicks */
				msg.msg[0] = '\0';
				if (msg.arg[2][0] != '\0')
					strlcat(msg.msg, msg.arg[2], sizeof(msg.msg));
				if (msg.arg[3][0] != '\0') {
					strlcat(msg.msg, " ", sizeof(msg.msg));
					strlcat(msg.msg, msg.arg[3], sizeof(msg.msg));
				}
				if (msg.arg[4][0] != '\0') {
					strlcat(msg.msg, " ", sizeof(msg.msg));
					strlcat(msg.msg, msg.arg[4], sizeof(msg.msg));
				}
				if (msg.arg[5][0] != '\0') {
					strlcat(msg.msg, " ", sizeof(msg.msg));
					strlcat(msg.msg, msg.arg[5], sizeof(msg.msg));
				}
				
				if (channel && channel->mode[0] == '\0')
					/* probably initial mode on join, wait for 324 */
					return true;
				
				chatter_printf(conn->chatter, conn,
				  channel ? channel->name : NULL,
				  "$B***$0 Mode change ($B%s %s$0) on $B%s$0 by $B%s$0",
				  msg.arg[1], msg.msg, msg.arg[0], user->nick);
				if (channel) {
					bool others = irc_parse_channel_mode_change(channel,
					  msg.arg[1], msg.msg);
					if (others)
						/*
						 * To simplify parsing mode changes like "+ik blah",
						 * just ask for the full mode now to get a 324
						 */
						irc_printf(conn, "MODE %s\r\n", channel->name);
				}
			}
			return true;
		}
		if (strcmp(msg.cmd, "NICK") == 0) {
			struct chatter_tab *tab;
			
			user = irc_parse_user(msg.source);
			if (strcasecmp(user->nick, conn->nick) == 0) {
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*** %s$0 is now known as $B%s$0",
				  user->nick, msg.msg);
				irc_change_user_nick(conn, NULL, user, msg.msg);
			}
			SLIST_FOREACH(channel, &conn->channels_list, list) {
				if (!irc_nick_is_in_channel(channel, user->nick))
					continue;
				
				if (!(settings.ignores & IGNORE_NICKS))
					chatter_printf(conn->chatter, conn, channel->name,
					  "$B*** %s$0 is now known as $B%s$0",
					  user->nick, msg.msg);
				irc_change_user_nick(conn, channel, user, msg.msg);
			}
			SLIST_FOREACH(tab, &conn->chatter->tabs_list, list) {
				if (tab->query_nick[0] &&
				  strcasecmp(tab->query_nick, user->nick) == 0) {
					strlcpy(tab->query_nick, user->nick,
					  sizeof(user->nick));
					conn->chatter->need_tab_bar_redraw = true;
				}
			}
			return true;
		}
		if (strcmp(msg.cmd, "NOTICE") == 0) {
			if (strchr(msg.source, '@') == NULL) {
				/* server notice */
				if (strncmp(msg.msg, "*** ", 4) == 0)
					chatter_printf(conn->chatter, conn, NULL,
					  "$B***$0 $/%s",
					  msg.msg + 4);
				else
					chatter_printf(conn->chatter, conn, NULL,
					  "$/%s",
					  msg.msg);
			} else if (msg.msg[0] == '\1') {
				/* MacIRC: a CTCP reply (PING, VERSION, TIME...) */
				char *reply = msg.msg + 1, *end;
				user = irc_parse_user(msg.source);
				if (lists_ignored(user->nick, user->username,
				  user->hostname))
					return true;
				if ((end = strchr(reply, '\1')))
					*end = '\0';
				if (strncmp(reply, "PING ", 5) == 0)
					chatter_printf(conn->chatter, conn,
					  irc_reply_dest(conn, user->nick),
					  "$B***$0 Ping reply from %s: %ld.%02ld seconds",
					  user->nick, (long)((TickCount() - strtoul(reply + 5,
					  NULL, 10)) / 60), (long)(((TickCount() -
					  strtoul(reply + 5, NULL, 10)) % 60) * 100 / 60));
				else
					chatter_printf(conn->chatter, conn,
					  irc_reply_dest(conn, user->nick),
					  "$B***$0 CTCP reply from %s:$/ %s", user->nick,
					  reply);
			} else {
				/* user notice */
				user = irc_parse_user(msg.source);
				if (lists_ignored(user->nick, user->username,
				  user->hostname))
					return true;
				chatter_printf(conn->chatter, conn, user->nick,
				  "$p$Bnotice:[$k%s$c($0%s@%s$B)]$0$/ %s",
				  user->nick, user->username, user->hostname, msg.msg);
			}
			return true;
		}
		if (strcmp(msg.cmd, "PART") == 0) {
			user = irc_parse_user(msg.source);
			if ((channel = irc_find_channel(conn, msg.arg[0]))) {
				if (strcmp(user->nick, conn->nick) == 0) {
					irc_dealloc_channel(channel);
					channel = NULL;
					/* we don't need to print anything */
				} else {
					irc_remove_nick_from_channel(channel, user->nick);
					sounds_event(SND_PART);
					if (!(settings.ignores & IGNORE_QUITS))
						chatter_printf(conn->chatter, conn, channel->name,
						  "$B*** %s ($0%s@%s$B)$0 has left $B%s$0",
						  user->nick, user->username, user->hostname,
						  msg.arg[0]);
				}
			}
			return true;
		}
		if (strcmp(msg.cmd, "QUIT") == 0) {
			user = irc_parse_user(msg.source);
			if (strcmp(user->nick, conn->nick) != 0)
				sounds_event(SND_PART);
			
			SLIST_FOREACH(channel, &conn->channels_list, list) {
				if (!irc_nick_is_in_channel(channel, user->nick))
					continue;
			
				irc_remove_nick_from_channel(channel, user->nick);
				if (!(settings.ignores & IGNORE_QUITS))
					chatter_printf(conn->chatter, conn, channel->name,
					  "$B*** %s ($0%s@%s$B)$0 has quit:$/ %s",
					  user->nick, user->username, user->hostname, msg.msg);
			}
			
			if (strcmp(user->nick, conn->nick) == 0) {
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*** %s ($0%s@%s$B)$0 has quit:$/ %s",
				  user->nick, user->username, user->hostname, msg.msg);
				conn->state = IRC_STATE_DEAD;
				return false;
			}
			return true;
		}
		if (strcmp(msg.cmd, "TOPIC") == 0) {
			user = irc_parse_user(msg.source);
			chatter_printf(conn->chatter, conn, msg.arg[0],
		  	  "$B***$0 Topic for $B%s$0 changed by $B%s$0:$/ %s",
			  msg.arg[0], user->nick, msg.msg);
			if ((channel = irc_find_channel(conn, msg.arg[0]))) {
				strlcpy(channel->topic, msg.msg, sizeof(channel->topic));
				if (channel->chatter)       /* MacIRC: the topic strip */
					channel->chatter->need_tab_bar_redraw = true;
			}
			return true;
		}
		if (strcmp(msg.cmd, "INVITE") == 0) {
			/* MacIRC */
			user = irc_parse_user(msg.source);
			if (lists_ignored(user->nick, user->username,
			  user->hostname))
				return true;
			sounds_event(SND_INVITE);
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 %s invites you to $B%s$0 (type /join %s)",
			  user->nick, msg.msg[0] ? msg.msg : msg.arg[1],
			  msg.msg[0] ? msg.msg : msg.arg[1]);
			return true;
		}
		if (strcmp(msg.cmd, "WALLOPS") == 0) {
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 Wallops from $B%s$0:$/ %s",
			  msg.source, msg.msg);
			return true;
		}

		goto unknown;
	}

	/* MacIRC: the Admin windows' replies */
	oper_numeric(conn, &msg);
	if (chanadmin_numeric(conn, &msg))
		return true;
	
	switch (msg.code) {
	case 0:
		goto unknown;
	case 1:
		/* MacIRC: registered; set the modes from Settings > Servers */
		if (settings.mode_invisible || settings.mode_wallops ||
		    settings.mode_snotice)
			irc_printf(conn, "MODE %s +%s%s%s\r\n", conn->nick,
			  settings.mode_invisible ? "i" : "",
			  settings.mode_wallops ? "w" : "",
			  settings.mode_snotice ? "s" : "");
		goto print_msg;
	case 2:
		/* welcome banners */
		goto print_msg;
	case 3:
	case 4:
	case 5:
		irc_parse_isupport(conn, &msg);	/* MacIRC */
		/* FALLTHROUGH */
	case 250:
	case 251:
	case 252:
	case 253:
	case 254:
	case 255:
	case 265:
	case 266:
		/* server stats: shown only after /lusers (MacIRC) */
		if (!conn->show_stats)
			return true;
		if (msg.code == 266)
			conn->show_stats = false;
		goto generic;
	case 221:
		/* user mode */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Mode for $B%s$0:$/ %s",
		  msg.arg[0], msg.arg[1]);
		return true;
	case 307:
		/* WHOIS regnick */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Authenticated:$/ %s",
		  msg.msg);
		return true;
	case 311:
		/* WHOIS nick: "nick :ident hostname * :name" */
		strlcpy(conn->current_whois, msg.arg[1], sizeof(conn->current_whois));
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** %s ($0%s@%s$B)$0",
		  msg.arg[1], msg.arg[2], msg.arg[3]);
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Name:$/ %s",
		  msg.msg);
		return true;
	case 312:
		/* WHOIS server */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Server:$/ %s (%s)",
		  msg.arg[2], msg.msg);
		return true;
	case 315:
		/* end of WHO */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s",
		  msg.msg);
		return true;
	case 317:
		/* WHOIS idle */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Idle:$/ %s %s",
		  msg.arg[2], msg.msg);
		return true;
	case 318:
		/* WHOIS end */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** `-------$0");
		memset(conn->current_whois, 0, sizeof(conn->current_whois));
		return true;
	case 319:
		/* WHOIS channels */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Channels:$/ %s",
		  msg.msg);
		return true;
	case 324:
		/* channel mode, concatenate args */
		msg.msg[0] = '\0';
		if (msg.arg[2][0] != '\0')
			strlcat(msg.msg, msg.arg[2], sizeof(msg.msg));
		if (msg.arg[3][0] != '\0') {
			strlcat(msg.msg, " ", sizeof(msg.msg));
			strlcat(msg.msg, msg.arg[3], sizeof(msg.msg));
		}
		if (msg.arg[4][0] != '\0') {
			strlcat(msg.msg, " ", sizeof(msg.msg));
			strlcat(msg.msg, msg.arg[4], sizeof(msg.msg));
		}
		if (msg.arg[5][0] != '\0') {
			strlcat(msg.msg, " ", sizeof(msg.msg));
			strlcat(msg.msg, msg.arg[5], sizeof(msg.msg));
		}
		if ((channel = irc_find_channel(conn, msg.arg[1]))) {
			/* MacIRC: asked again after a change (or by Channel
			   Admin) and nothing new: already shown */
			if (channel->mode[0] &&
			  strcmp(channel->mode, msg.arg[2]) == 0) {
				userlist_changed();
				return true;
			}
			if (channel->chatter && channel->mode[0] == '\0') {
				/* initial mode set from join is unimportant */
				tab = chatter_find_tab(conn->chatter, conn, msg.arg[1]);
				if (tab)
					tab->ignore_activity = true;
			}
			/* MacIRC: just the letters (a key or limit after them
			   could be mistaken for more) */
			strlcpy(channel->mode, msg.arg[2], sizeof(channel->mode));
			if (channel->chatter)
				channel->chatter->need_tab_bar_redraw = true;
			userlist_changed();     /* MacIRC: its mode switches */
		}
		chatter_printf(conn->chatter, conn, msg.arg[1],
		  "$B***$0 Mode for $B%s$0:$/ %s",
		  msg.arg[1], msg.msg);
		if (tab)
			tab->ignore_activity = false;
		return true;
	case 328:
		/* channel URL, we probably can't do anything with it anyway */
		return true;
	case 329:
		/* channel creation timestamp */
		return true;
	case 330:
		/* WHOIS account */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Account:$/ %s %s",
		  msg.msg, msg.arg[2]);
		return true;
	case 331:
		/* no TOPIC */
		chatter_printf(conn->chatter, conn, msg.arg[1],
		  "$B***$0 No topic is set for $B%s$0",
		  msg.arg[1]);
		if ((channel = irc_find_channel(conn, msg.arg[1])))
			channel->topic[0] = '\0';
		return true;
	case 332:
		/* TOPIC */
		chatter_printf(conn->chatter, conn, msg.arg[1],
		  "$B***$0 Topic for $B%s$0:$/ %s",
		  msg.arg[1], msg.msg);
		if ((channel = irc_find_channel(conn, msg.arg[1]))) {
			strlcpy(channel->topic, msg.msg, sizeof(channel->topic));
			if (channel->chatter)       /* MacIRC: the topic strip */
				channel->chatter->need_tab_bar_redraw = true;
		}
		return true;
	case 333: {
		/* TOPIC creator */
		unsigned long ts;
		
		user = irc_parse_user(msg.arg[2]);
		
		/* TODO: convert unix to mac time, strftime */
		sscanf(msg.arg[3], "%ld", &ts);
		
		chatter_printf(conn->chatter, conn, msg.arg[1],
		  "$B***$0 Topic set by $B%s$0",
		  user->nick);
		return true;
	}
	case 338:
	case 378:
		/* WHOIS host */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Host:$/ %s %s",
		  msg.msg, msg.arg[2]);
		return true;
	case 352:
		/* WHO output */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s %s@%s (%s)",
		  msg.arg[1], msg.arg[2], msg.arg[3], msg.msg);
		return true;
	case 353:
		/* NAMES output */
		if ((channel = irc_find_channel(conn, msg.arg[2])))
			irc_buffer_names(channel, msg.msg);
		return true;
	case 366:
		/* end of NAMES output */
		if ((channel = irc_find_channel(conn, msg.arg[1]))) {
			SetCursor(*(GetCursor(watchCursor)));
			irc_parse_buffered_names(channel);
			chatter_sync_nick_list(channel->chatter, channel);
			SetCursor(&arrow);
		}
		return true;
	case 372:
	case 375:
		/* MOTD */
		if (conn->hide_motd)
			return true;
		goto print_msg;
	case 376:
	case 422:
		/* end of MOTD (or no MOTD) */
		if (!conn->did_autojoin) {
			conn->did_autojoin = true;
			oper_autologin(conn);	/* MacIRC: Admin > Server Operator */
			conn->reconnects = 0;	/* MacIRC: connected again */
			irc_notify_start(conn);	/* MacIRC: Settings > Lists */
			if (conn->channel_autojoin && conn->channel_autojoin[0])
				irc_printf(conn, "JOIN %s\r\n", conn->channel_autojoin);
			irc_run_autoexec(conn);
		}
		if (conn->hide_motd)
			return true;
		goto print_msg;
	case 396:
		/* Cloak */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s %s",
		  msg.arg[1], msg.msg);
		return true;
	case 433: {
		/* Nick in use: MacIRC tries the alternate nickname (Settings >
		   User) once, then appends a _ */
		char *new_nick;
		size_t len;
		
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s: %s",
		  msg.arg[1], msg.msg);
		
		if (!conn->tried_alt_nick && settings.alt_nick[0] &&
		    strcasecmp(conn->nick, settings.alt_nick) != 0) {
			conn->tried_alt_nick = true;
			new_nick = xstrdup(settings.alt_nick);
		} else {
			new_nick = xmalloc(strlen(conn->nick) + 2);
			sprintf(new_nick, "%s_", conn->nick);
		}
		xfree(&conn->nick);
		conn->nick = new_nick;
		chatter_update_titlebar(conn->chatter);
		
		len = snprintf(conn->line, sizeof(conn->line),
		  "NICK %s\r\n", conn->nick);
		irc_send(conn, conn->line, len);
		return true;
	}
	case 461:
		/* not enough args */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 $B%s$0$/: %s",
		  msg.arg[1], msg.msg);
		return true;
	case 475:
		/* can't join channel */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Can't join $B%s$0$/: %s",
		  msg.arg[1], msg.msg);
		return true;
	case 481:
		/* not oper */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 You can't do that thing if you ain't got that "
		    "swing:$/: %s",
		  msg.msg);
		return true;
	case 482:
		/* not op */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Can't do that on $B%s$0$/: %s",
		  msg.arg[1], msg.msg);
		return true;
	case 502:
		/* error */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s",
		  msg.msg);
		return true;
	case 671:
		/* WHOIS server */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, conn->current_whois),
		  "$B*** |$0 Connection:$/ %s",
		  msg.msg);
		return true;
	case 730:
		/* monitor online */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 $B%s$0$/ %s online",
		  msg.msg, strstr(msg.msg, ",") ? "are" : "is");
		if (conn->chatter->focusable)
			notify(conn->chatter->focusable, NULL, NULL);
		return true;
	case 731:
		/* monitor offline */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 $B%s$0$/ %s offline",
		  msg.msg, strstr(msg.msg, ",") ? "are" : "is");
		return true;
	case 732:
		/* monitor list */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Monitor list: %s",
		  msg.msg);
		return true;
	case 733:
		/* end of monitor list */
		return true;
	case 734:
		/* monitor error */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Monitor error: %s",
		  msg.msg);
		return true;
	case 900:
		/* nickserv login */
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0$/ %s",
		  msg.msg);
		return true;
	case 903:
		/* MacIRC: SASL: logged in */
		irc_sasl_end(conn, NULL);
		return true;
	case 902:
	case 904:
	case 905:
	case 906:
	case 907:
	case 908:
		/* MacIRC: SASL: not logged in (902 nick locked, 904 wrong
		   account or password, 905 too long, 906 aborted, 907 already,
		   908 the mechanisms it has) */
		if (msg.code == 908)
			return true;
		irc_sasl_end(conn, msg.msg[0] ? msg.msg : "the server refused it");
		return true;
	/* MacIRC: replies Wallops didn't format */
	case 301:
		/* away */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, msg.arg[1]),
		  "$B***$0 %s is away:$/ %s", msg.arg[1], msg.msg);
		return true;
	case 302:
	case 303:
		if (msg.code == 303 && conn->ison_pending) {
			irc_notify_ison(conn, msg.msg);	/* MacIRC: notify list */
			return true;
		}
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 %s$/ %s", msg.code == 303 ? "On IRC:" : "Userhost:",
		  msg.msg[0] ? msg.msg : "(nobody)");
		return true;
	case 321:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Channel list: channel (users) topic");
		return true;
	case 322:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 $B%s$0 (%s)$/ %s", msg.arg[1], msg.arg[2], msg.msg);
		return true;
	case 323:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 End of channel list");
		return true;
	case 314:
		/* whowas */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, msg.arg[1]),
		  "$B*** %s was ($0%s@%s$B)$0$/ %s",
		  msg.arg[1], msg.arg[2], msg.arg[3], msg.msg);
		return true;
	case 341:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Invited %s to %s", msg.arg[1], msg.arg[2]);
		return true;
	case 351:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Server %s runs %s$/ %s", msg.arg[2], msg.arg[1],
		  msg.msg);
		return true;
	case 364:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Link: %s - %s$/ %s", msg.arg[1], msg.arg[2], msg.msg);
		return true;
	case 367:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Ban on %s: $B%s$0 (set by %s)", msg.arg[1],
		  msg.arg[2], msg.arg[3][0] ? msg.arg[3] : "?");
		return true;
	case 391:
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Time on %s:$/ %s", msg.arg[1], msg.msg);
		return true;
	default:
		goto generic;
	}

generic:
	/* MacIRC: any other reply, readably: the arguments after our own nick,
	   then the text; errors (400-599) marked as such */
	{
		char text[512];
		short a, len = 0;

		text[0] = '\0';
		for (a = 1; a < IRC_MSG_MAX_ARGS && msg.arg[a][0]; a++)
			len += snprintf(text + len, sizeof(text) - len, "%s ",
			  msg.arg[a]);
		/* "no such nick" after a /whois or a ping: where it was asked */
		chatter_printf(conn->chatter, conn,
		  (msg.code == 401 || msg.code == 406) ?
		  irc_reply_dest(conn, msg.arg[1]) : NULL, "%s%s$/ %s",
		  (msg.code >= 400 && msg.code < 600) ? "$B*!*$0 " : "$B***$0 ",
		  text, msg.msg);
	}
	return true;
	
print_msg:
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0$/ %s",
	  msg.msg);
	return true;
	
unknown:
	/* MacIRC: a message MacIRC has no special handling for, readably:
	   who sent it, the command and its arguments, then the text */
	{
		char text[512];
		short a, len = 0;

		text[0] = '\0';
		for (a = 0; a < IRC_MSG_MAX_ARGS && msg.arg[a][0]; a++)
			len += snprintf(text + len, sizeof(text) - len, "%s ",
			  msg.arg[a]);
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 %s %s %s$/ %s", msg.source[0] ? msg.source : "server",
		  msg.cmd, text, msg.msg);
	}
	return true;
}

/* MacIRC: where replies about nick go: a private chat with them if one is
   open, else the window the request came from (reply_to), else the
   console (NULL) */
static char *
irc_reply_dest(struct irc_connection *conn, const char *nick)
{
	if (nick && nick[0] &&
	    chatter_find_tab(conn->chatter, conn, (char *)nick))
		return (char *)nick;
	if (conn->reply_to[0] &&
	    chatter_find_tab(conn->chatter, conn, conn->reply_to))
		return conn->reply_to;
	return NULL;
}

/* MacIRC: remember the window a request was typed or clicked in */
static void
irc_note_reply_to(struct irc_connection *conn, struct irc_channel *channel,
  char *query_nick)
{
	if (channel)
		strlcpy(conn->reply_to, channel->name, sizeof(conn->reply_to));
	else if (query_nick)
		strlcpy(conn->reply_to, query_nick, sizeof(conn->reply_to));
	else
		conn->reply_to[0] = '\0';
}

/* MacIRC: an optional leading #channel in args, else the current tab's */
static char *
irc_channel_arg(struct irc_connection *conn, char **args,
  struct irc_channel *channel)
{
	if (*args && irc_is_channel(conn, *args))
		return strsep(args, " ");
	return channel ? channel->name : NULL;
}

/* ------------------------------------------------------------------ */
/* MacIRC: logging in to an account as we connect (SASL PLAIN, over   */
/* TLS normally): CAP LS, CAP REQ :sasl, AUTHENTICATE PLAIN, the login, */
/* then CAP END whatever happened                                      */
/* ------------------------------------------------------------------ */

static const char b64[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t
base64(const unsigned char *in, size_t len, char *out)
{
	size_t i, o = 0;
	unsigned long v;

	for (i = 0; i < len; i += 3) {
		v = (unsigned long)in[i] << 16;
		if (i + 1 < len)
			v |= (unsigned long)in[i + 1] << 8;
		if (i + 2 < len)
			v |= in[i + 2];
		out[o++] = b64[(v >> 18) & 63];
		out[o++] = b64[(v >> 12) & 63];
		out[o++] = i + 1 < len ? b64[(v >> 6) & 63] : '=';
		out[o++] = i + 2 < len ? b64[v & 63] : '=';
	}
	out[o] = '\0';
	return o;
}

/* ends the login (failed: why, or NULL if it worked) and registration */
static void
irc_sasl_end(struct irc_connection *conn, const char *failed)
{
	struct sasl_entry *sasl = settings_find_sasl(conn->hostname, conn->port);

	if (conn->sasl_state == SASL_NONE || conn->sasl_state == SASL_DONE)
		return;
	if (failed)
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!*$0 Not logged in to account $B%s$0:$/ %s",
		  sasl ? sasl->account : "", failed);
	else
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Logged in to account $B%s$0",
		  sasl ? sasl->account : "");
	conn->sasl_state = SASL_DONE;
	irc_printf(conn, "CAP END\r\n");
}

static void
irc_sasl_cap(struct irc_connection *conn, struct irc_msg *msg)
{
	const char *sub = msg->arg[1];
	bool more = strcmp(msg->arg[2], "*") == 0;	/* LS continues */
	char caps[sizeof(msg->msg)], *p, *t;

	if (conn->sasl_state == SASL_NONE || conn->sasl_state == SASL_DONE)
		return;
	strlcpy(caps, msg->msg, sizeof(caps));
	if (strcmp(sub, "LS") == 0 && conn->sasl_state == SASL_CAP_LS) {
		for (p = caps; (t = strsep(&p, " ")) != NULL; )
			if (strcmp(t, "sasl") == 0 || strncmp(t, "sasl=", 5) == 0)
				conn->sasl_offered = true;
		if (more)
			return;
		if (!conn->sasl_offered) {
			irc_sasl_end(conn, "this server doesn't offer it");
			return;
		}
		conn->sasl_state = SASL_CAP_REQ;
		irc_printf(conn, "CAP REQ :sasl\r\n");
	} else if (strcmp(sub, "ACK") == 0 &&
	  conn->sasl_state == SASL_CAP_REQ) {
		conn->sasl_state = SASL_AUTH;
		irc_printf(conn, "AUTHENTICATE PLAIN\r\n");
	} else if (strcmp(sub, "NAK") == 0) {
		irc_sasl_end(conn, "the server wouldn't start it");
	}
}

/* "account\0account\0password", in base64, 400 characters a line */
static void
irc_sasl_send_login(struct irc_connection *conn)
{
	struct sasl_entry *sasl = settings_find_sasl(conn->hostname, conn->port);
	unsigned char plain[1 + 32 + 32 + 64];
	char enc[((sizeof(plain) + 2) / 3) * 4 + 1], piece[401];
	size_t a, p, n, len, i;

	if (sasl == NULL) {
		irc_printf(conn, "AUTHENTICATE *\r\n");	/* abort */
		return;
	}
	a = strlen(sasl->account);
	/* the password as the server expects it: UTF-8 */
	{
		char *u = NULL;
		const char *pw = settings_pw(sasl->password);
		p = macroman_to_utf8_string((char *)pw, strlen(pw), &u);
		if (u == NULL || p > 64) {
			if (u)
				xfree(&u);
			irc_printf(conn, "AUTHENTICATE *\r\n");
			return;
		}
		memcpy(plain + 1 + 64, u, p);	/* parked: copied below */
		memset(u, 0, p);
		xfree(&u);
	}
	n = 0;
	memcpy(plain + n, sasl->account, a);
	n += a;
	plain[n++] = '\0';
	memcpy(plain + n, sasl->account, a);
	n += a;
	plain[n++] = '\0';
	memmove(plain + n, plain + 1 + 64, p);
	n += p;
	len = base64(plain, n, enc);
	memset(plain, 0, sizeof(plain));
	for (i = 0; i < len; i += 400) {
		strlcpy(piece, enc + i, sizeof(piece));
		irc_printf(conn, "AUTHENTICATE %s\r\n", piece);
	}
	if (len % 400 == 0)
		irc_printf(conn, "AUTHENTICATE +\r\n");
	memset(enc, 0, sizeof(enc));
}

/* ------------------------------------------------------------------ */
/* MacIRC: what the server supports (numeric 005, ISUPPORT)            */
/* ------------------------------------------------------------------ */

static void
irc_isupport_token(struct irc_connection *conn, const char *t)
{
	const char *v;

	if (strncmp(t, "PREFIX=", 7) == 0) {
		/* "(qaohv)~&@%+" */
		v = t + 7;
		if (*v == '\0') {
			conn->prefix_modes[0] = conn->prefix_chars[0] = '\0';
		} else if (*v == '(') {
			const char *close = strchr(v, ')');
			size_t n;
			if (close == NULL)
				return;
			n = close - v - 1;
			if (n == 0 || n >= sizeof(conn->prefix_modes) ||
			  strlen(close + 1) != n)
				return;
			memcpy(conn->prefix_modes, v + 1, n);
			conn->prefix_modes[n] = '\0';
			strlcpy(conn->prefix_chars, close + 1,
			  sizeof(conn->prefix_chars));
		}
	} else if (strncmp(t, "MONITOR", 7) == 0 &&
	  (t[7] == '\0' || t[7] == '=')) {
		conn->has_monitor = true;
	} else if (strncmp(t, "CHANTYPES=", 10) == 0) {
		strlcpy(conn->chantypes, t + 10, sizeof(conn->chantypes));
	} else if (strncmp(t, "CHANMODES=", 10) == 0) {
		strlcpy(conn->chanmodes, t + 10, sizeof(conn->chanmodes));
	}
}

static void
irc_parse_isupport(struct irc_connection *conn, struct irc_msg *msg)
{
	char rest[sizeof(msg->msg)], *p, *t;
	short i;

	/* the first tokens are in the arguments (after our nick), the rest
	   in the message, until the ":are supported by this server" */
	for (i = 1; i < IRC_MSG_MAX_ARGS && msg->arg[i][0]; i++)
		if (msg->arg[i][0] != ':')
			irc_isupport_token(conn, msg->arg[i]);
	if (i < IRC_MSG_MAX_ARGS)
		return;		/* all of them fit */
	strlcpy(rest, msg->msg, sizeof(rest));
	p = rest;
	while ((t = strsep(&p, " ")) != NULL) {
		if (t[0] == ':')
			break;
		if (t[0])
			irc_isupport_token(conn, t);
	}
}

bool
irc_is_channel(struct irc_connection *conn, const char *name)
{
	const char *types = conn && conn->chantypes[0] ? conn->chantypes :
	  "#&";

	return name && name[0] && strchr(types, name[0]) != NULL;
}

/* the flags bit for the prefix at index i ("qaohv": q is the highest) */
static short
irc_rank_bit(struct irc_connection *conn, short i)
{
	return 1 << (strlen(conn->prefix_modes) - 1 - i);
}

/* the rank index of a mode letter ('o') or symbol ('@'), or -1 */
static short
irc_rank_of(struct irc_connection *conn, char c, bool symbol)
{
	const char *p = strchr(symbol ? conn->prefix_chars : conn->prefix_modes,
	  c);

	return (c && p) ? p - (symbol ? conn->prefix_chars :
	  conn->prefix_modes) : -1;
}

char
irc_nick_prefix(struct irc_connection *conn, short flags)
{
	short i, n = strlen(conn->prefix_modes);

	for (i = 0; i < n; i++)
		if (flags & irc_rank_bit(conn, i))
			return conn->prefix_chars[i];
	return '\0';
}

/* has the rank of mode letter m, or a higher one */
static bool
irc_nick_at_least(struct irc_connection *conn, short flags, char m)
{
	short r = irc_rank_of(conn, m, false), i;

	if (r < 0)
		return false;
	for (i = 0; i <= r; i++)
		if (flags & irc_rank_bit(conn, i))
			return true;
	return false;
}

bool
irc_nick_is_op(struct irc_connection *conn, short flags)
{
	return irc_nick_at_least(conn, flags, 'o');
}

bool
irc_nick_is_halfop(struct irc_connection *conn, short flags)
{
	return !irc_nick_is_op(conn, flags) &&
	  irc_nick_at_least(conn, flags, 'h');
}

bool
irc_nick_is_voice(struct irc_connection *conn, short flags)
{
	return !irc_nick_is_op(conn, flags) &&
	  !irc_nick_is_halfop(conn, flags) &&
	  irc_nick_at_least(conn, flags, 'v');
}

/* does channel mode m take an argument (when set: add)? */
static bool
irc_mode_takes_arg(struct irc_connection *conn, char m, bool add)
{
	const char *p = conn->chanmodes;
	short group = 0;

	if (irc_rank_of(conn, m, false) >= 0)
		return true;			/* a rank: a nick */
	for (; *p; p++) {
		if (*p == ',') {
			group++;
			continue;
		}
		if (*p == m)
			/* A (lists) and B always; C only when set; D never */
			return group <= 1 || (group == 2 && add);
	}
	return false;
}

/* MacIRC: commands Wallops didn't have. Returns true if arg0 was one. */
static bool
irc_more_commands(struct irc_connection *conn, struct irc_channel *channel,
  char *query_nick, char *arg0, char *args)
{
	char *chan, *who;
	static const char *simple[] = {
		/* sent as the server command, with any arguments */
		"motd", "info", "admin", "links", "time", "version", "lusers",
		"ison", "userhost", "whowas", "oper", "knock", "stats",
		/* server operators' */
		"kline", "unkline", "gline", "ungline", "rehash", NULL
	};
	short i;

	if (strcasecmp(arg0, "help") == 0) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 Commands: /join /part /cycle /msg /query /notice /me "
		  "/nick /away /back /list /names /topic /invite /kick /ban "
		  "/unban /kb /op /deop /voice /devoice /mode /umode /who /whois "
		  "/whowas /ctcp /ping /version /time /motd /lusers /info /admin "
		  "/links /ison /userhost /oper /knock /stats /monitor /quote "
		  "/kill /kline /unkline /gline /ungline /wallops /rehash "
		  "/ignore /unignore /notify /unnotify "
		  "/clear /close /connect /server /reconnect /disconnect /quit");
		return true;
	}
	if (strcasecmp(arg0, "list") == 0) {
		irc_printf(conn, "LIST%s%s\r\n", args ? " " : "", args ? args : "");
		return true;
	}
	/* MacIRC: Settings > Lists from the Input Line */
	if (strcasecmp(arg0, "ignore") == 0 || strcasecmp(arg0, "unignore") == 0 ||
	  strcasecmp(arg0, "notify") == 0 || strcasecmp(arg0, "unnotify") == 0) {
		bool un = (arg0[0] == 'u' || arg0[0] == 'U');
		bool ign = strcasecmp(arg0 + (un ? 2 : 0), "ignore") == 0;
		char *list = ign ? lists_ignore : lists_notify;
		who = args ? strsep(&args, " ") : NULL;
		if (who == NULL || *who == '\0') {
			if (un)
				goto not_enough;
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 %s:$/ %s", ign ? "Ignoring" : "Notify list",
			  list[0] ? list : "(nobody)");
			return true;
		}
		if (un ? lists_remove(list, who) : lists_add(list, who))
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 %s $B%s$0", un ? (ign ? "No longer ignoring" :
			  "No longer watching for") : (ign ? "Ignoring" :
			  "Watching for"), who);
		else
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 $B%s$0 %s", who, un ? "isn't on the list" :
			  "is on the list already");
		if (!ign)
			irc_notify_changed();
		return true;
	}
	if (strcasecmp(arg0, "wallops") == 0) {
		if (args == NULL || *args == '\0')
			goto not_enough;
		irc_printf(conn, "WALLOPS :%s\r\n", args);
		return true;
	}
	if (strcasecmp(arg0, "kill") == 0) {
		/* /kill nick [reason] */
		who = args ? strsep(&args, " ") : NULL;
		if (who == NULL || *who == '\0')
			goto not_enough;
		irc_printf(conn, "KILL %s :%s\r\n", who,
		  args && *args ? args : "Killed");
		return true;
	}
	if (strcasecmp(arg0, "names") == 0) {
		chan = irc_channel_arg(conn, &args, channel);
		irc_printf(conn, "NAMES%s%s\r\n", chan ? " " : "", chan ? chan : "");
		return true;
	}
	if (strcasecmp(arg0, "notice") == 0) {
		who = args ? strsep(&args, " ") : NULL;
		if (who == NULL || args == NULL)
			goto not_enough;
		chatter_printf(conn->chatter, conn, NULL,
		  "$B-> -%s-$0$/ %s", who, args);
		irc_printf(conn, "NOTICE %s :%s\r\n", who, args);
		return true;
	}
	if (strcasecmp(arg0, "away") == 0) {
		irc_printf(conn, "AWAY :%s\r\n", args ? args :
		  settings.away_msg[0] ? settings.away_msg : "Away");
		return true;
	}
	if (strcasecmp(arg0, "back") == 0) {
		irc_printf(conn, "AWAY\r\n");
		return true;
	}
	if (strcasecmp(arg0, "invite") == 0) {
		who = args ? strsep(&args, " ") : NULL;
		chan = irc_channel_arg(conn, &args, channel);
		if (who == NULL || chan == NULL)
			goto not_enough;
		irc_printf(conn, "INVITE %s %s\r\n", who, chan);
		return true;
	}
	if (strcasecmp(arg0, "kick") == 0 || strcasecmp(arg0, "kb") == 0 ||
	  strcasecmp(arg0, "kickban") == 0) {
		chan = irc_channel_arg(conn, &args, channel);
		who = args ? strsep(&args, " ") : NULL;
		if (chan == NULL || who == NULL)
			goto not_enough;
		if (strcasecmp(arg0, "kick") != 0)
			irc_printf(conn, "MODE %s +b %s!*@*\r\n", chan, who);
		irc_printf(conn, "KICK %s %s :%s\r\n", chan, who,
		  args ? args : who);
		return true;
	}
	if (strcasecmp(arg0, "ban") == 0 || strcasecmp(arg0, "unban") == 0) {
		chan = irc_channel_arg(conn, &args, channel);
		who = args ? strsep(&args, " ") : NULL;
		if (chan == NULL || who == NULL)
			goto not_enough;
		/* a bare nick becomes nick!*@* */
		if (strchr(who, '!') || strchr(who, '@'))
			irc_printf(conn, "MODE %s %cb %s\r\n", chan,
			  arg0[0] == 'u' || arg0[0] == 'U' ? '-' : '+', who);
		else
			irc_printf(conn, "MODE %s %cb %s!*@*\r\n", chan,
			  arg0[0] == 'u' || arg0[0] == 'U' ? '-' : '+', who);
		return true;
	}
	if (strcasecmp(arg0, "cycle") == 0) {
		chan = irc_channel_arg(conn, &args, channel);
		if (chan == NULL)
			goto not_enough;
		irc_printf(conn, "PART %s\r\nJOIN %s\r\n", chan, chan);
		return true;
	}
	if (strcasecmp(arg0, "ctcp") == 0 || strcasecmp(arg0, "ping") == 0 ||
	    strcasecmp(arg0, "version") == 0 || strcasecmp(arg0, "time") == 0 ||
	    strcasecmp(arg0, "whowas") == 0)
		irc_note_reply_to(conn, channel, query_nick);
	if (strcasecmp(arg0, "ctcp") == 0) {
		who = args ? strsep(&args, " ") : NULL;
		if (who == NULL || args == NULL)
			goto not_enough;
		for (i = 0; args[i] && args[i] != ' '; i++)
			if (args[i] >= 'a' && args[i] <= 'z')
				args[i] -= 32;  /* CTCP commands are upper case */
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, who),
		  "$B***$0 CTCP %s to %s", args, who);
		irc_printf(conn, "PRIVMSG %s :\1%s\1\r\n", who, args);
		return true;
	}
	if (strcasecmp(arg0, "ping") == 0) {
		who = args ? strsep(&args, " ") : query_nick;
		if (who == NULL)
			goto not_enough;
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, who),
		  "$B***$0 CTCP PING to %s", who);
		irc_printf(conn, "PRIVMSG %s :\1PING %lu\1\r\n", who,
		  (unsigned long)TickCount());
		return true;
	}
	if ((strcasecmp(arg0, "version") == 0 || strcasecmp(arg0, "time") == 0) &&
	  args && args[0] != '\0' && strchr(args, '.') == NULL) {
		/* /version nick, /time nick: ask the user (CTCP); with a server
		   name, or nothing, ask the server (below) */
		who = strsep(&args, " ");
		chatter_printf(conn->chatter, conn, irc_reply_dest(conn, who),
		  "$B***$0 CTCP %s to %s", arg0[0] == 'v' || arg0[0] == 'V' ?
		  "VERSION" : "TIME", who);
		irc_printf(conn, "PRIVMSG %s :\1%s\1\r\n", who,
		  arg0[0] == 'v' || arg0[0] == 'V' ? "VERSION" : "TIME");
		return true;
	}
	for (i = 0; simple[i]; i++) {
		if (strcasecmp(arg0, simple[i]) == 0) {
			char cmd[16];
			short j;
			for (j = 0; simple[i][j] && j < (short)sizeof(cmd) - 1; j++)
				cmd[j] = simple[i][j] - 32;
			cmd[j] = '\0';
			if (strcasecmp(arg0, "lusers") == 0)
				conn->show_stats = true;
			irc_printf(conn, "%s%s%s\r\n", cmd, args ? " " : "",
			  args ? args : "");
			return true;
		}
	}
	return false;

not_enough:
	chatter_printf(conn->chatter, conn, NULL,
	  "$B*!*$0 Not enough parameters given (see /help)");
	return true;
}

void
irc_process_input(struct irc_connection *conn, struct irc_channel *channel,
  char *query_nick, char *str)
{
	struct chatter_tab *tab;
	char *arg0, *arg1, *channel_name;
	size_t n;
	bool say = false;
	
	/* check for commands that don't require a connection */
	if (strcasecmp(str, "/quit") == 0 ||
	  strncasecmp(str, "/quit ", 6) == 0)
	{
		str++;
		arg0 = strsep(&str, " ");

		/* MacIRC: /quit [message] says goodbye on every connection */
		if (str && *str)
			strlcpy(irc_farewell, str, sizeof(irc_farewell));
		remember_windows();
		if (focusables_quit())
			macirc_quit();
		return;
	}
	if (strcasecmp(str, "/connect") == 0 ||
	  strncasecmp(str, "/connect ", 9) == 0 ||
	  strcasecmp(str, "/recon") == 0 ||
	  strcasecmp(str, "/reconnect") == 0 ||
	  strcasecmp(str, "/server") == 0 ||
	  strncasecmp(str, "/server ", 8) == 0) {
		struct irc_connection *new;
		struct chatter_tab *tab;
		struct chatter *w;
		char *autojoin = NULL;
		size_t len;
		
		str++;
		arg0 = strsep(&str, " ");
		if (strcasecmp(arg0, "server") == 0 && str == NULL)
			goto not_enough_params;

		/* build a new list of autojoin channels based on what's joined
		   (MacIRC: from every window, channels having their own) */
		len = 0;
		SLIST_FOREACH(w, &chatters_list, list)
			SLIST_FOREACH(tab, &w->tabs_list, list) {
				if (tab->conn == conn && tab->channel)
					len += strlen(tab->channel->name) + 1;
			}
		if (len) {
			autojoin = xmalloc(len);
			if (autojoin == NULL) {
				chatter_printf(conn->chatter, conn, NULL,
				  "$B*!*$0 Can't allocate memory for autojoin");
				return;
			}
			autojoin[0] = '\0';
			SLIST_FOREACH(w, &chatters_list, list)
				SLIST_FOREACH(tab, &w->tabs_list, list) {
					if (tab->conn == conn && tab->channel) {
						if (autojoin[0])
							strlcat(autojoin, ",", len);
						strlcat(autojoin, tab->channel->name, len);
					}
				}
		}
		
		new = irc_connect(conn->chatter, str ? str : conn->hostname,
		  conn->port, conn->password, conn->nick, conn->ident,
		  conn->realname, conn->hide_motd, autojoin, conn->use_tls);
		new->reconnects = conn->reconnects;	/* MacIRC */
		
		/* MacIRC: the new connection may still be looking up the
		   server, connecting, or starting TLS here */
		if (new->state == IRC_STATE_RESOLVING ||
		  new->state == IRC_STATE_CONNECTING ||
		  new->state == IRC_STATE_UNREGISTERED ||
		  new->state == IRC_STATE_TLS_HANDSHAKE) {
			/* the new connection succeeded, kill the old one */
			if (conn->state == IRC_STATE_CONNECTED)
				irc_close_connection(conn);

			/* MacIRC: every window's tabs, not just the server
			   window's (a channel's window would keep the old,
			   freed, connection) */
			SLIST_FOREACH(w, &chatters_list, list)
				SLIST_FOREACH(tab, &w->tabs_list, list) {
					if (tab->conn == conn)
						tab->conn = new;
				}

			/* move channels to new connection (MacIRC: into its
			   list, with no one in them until the server says who's
			   there on rejoining) */
			while ((channel = SLIST_FIRST(&conn->channels_list))) {
				SLIST_REMOVE_HEAD(&conn->channels_list, list);
				channel->connection = new;
				if (channel->nicks)
					xfree(&channel->nicks);
				channel->nnicks = channel->nicks_size = 0;
				channel->first_nick = 0;
				channel->mode[0] = '\0';
				SLIST_APPEND(&new->channels_list, channel, irc_channel,
				  list);
			}
			userlist_changed();
		
			irc_dealloc_connection(conn);
			
			new->chatter->need_tab_bar_redraw = true;
		} else {
			/* just keep the old one */
			irc_dealloc_connection(new);
			/* MacIRC: trying again after a drop: later, then */
			if (conn->reconnects > 0)
				irc_schedule_reconnect(conn);
		}
		
		return;
	}

	/* MacIRC: /disconnect while connecting or logging in stops it, and
	   while waiting to reconnect stops that */
	if (conn != NULL && conn->state < IRC_STATE_CONNECTED &&
	  irc_is_disconnect(str)) {
		if (conn->state > IRC_STATE_DEAD) {
			conn->user_quit = true;
			irc_close_connection(conn);
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 Stopped connecting");
			/* the state changed outside the idle loop, which would
			   otherwise leave the title and tab saying connecting */
			conn->chatter->need_tab_bar_redraw = true;
		} else if (conn->reconnect_at) {
			conn->reconnect_at = 0;
			conn->user_quit = true;
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 Not reconnecting");
		} else
			goto not_connected;
		return;
	}

	/* everything else requires an active connection */
	
	if (conn == NULL || conn->state < IRC_STATE_CONNECTED)
		goto not_connected;
	
	if (strncasecmp(str, "/say ", 5) == 0) {
		say = true;
		strsep(&str, " ");
	}

	/* MacIRC: in a DCC chat window ("=nick"), lines go over DCC */
	if (query_nick != NULL && query_nick[0] == '=' &&
	    (say || str[0] != '/' || strncasecmp(str, "/me ", 4) == 0)) {
		dcc_chat_say(conn, query_nick, str);
		return;
	}

	if (say || str[0] != '/') {
		if (channel != NULL) {
			irc_printf(conn, "PRIVMSG %s :%s\r\n", channel->name, str);
			chatter_printf(conn->chatter, conn, channel->name,
			  "$o<$B%s$0>$/ %s",
			  conn->nick, str);
		} else if (query_nick != NULL) {
			irc_printf(conn, "PRIVMSG %s :%s\r\n", query_nick, str);
			chatter_printf(conn->chatter, conn, query_nick,
			  "$o<$B%s$0>$/ %s",
			  conn->nick, str);
		} else
			goto not_in_channel;
		return;
	}
	
	/* skip / */
	str++;

	arg0 = strsep(&str, " ");
	
	/* special cases: send as-is */
	if (strcasecmp(arg0, "quote") == 0 || strcasecmp(arg0, "raw") == 0) {
		if (str == NULL)
			goto not_enough_params;
		irc_printf(conn, "%s\r\n", str);
		return;
	}

	/* MacIRC: the other standard commands */
	if (irc_more_commands(conn, channel, query_nick, arg0, str))
		return;
	
	if (str && irc_is_channel(conn, str))
		/* channel specified */
		channel_name = strsep(&str, " ");
	else if (channel)
		/* use channel of current tab */
		channel_name = channel->name;
	else
		channel_name = NULL;
			
	if (strcasecmp(arg0, "clear") == 0) {
		chatter_clear_messages(conn->chatter, conn->chatter->current_tab);
		return;
	}
	if (strcasecmp(arg0, "close") == 0) {
		/* MacIRC: the tab (or window) this was typed in */
		struct chatter_tab *ctab = (channel || query_nick) ?
		  chatter_find_tab(conn->chatter, conn,
		  channel ? channel->name : query_nick) : NULL;
		if (ctab != NULL)
			chatter_close_tab(ctab->chatter, ctab);
		else
			chatter_printf(conn->chatter, conn, NULL,
			  "cannot close server tab, use /disconnect",
			  arg0);
		return;
	}
	if (strcasecmp(arg0, "deop") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_do_mode_to_users(conn, channel_name, "-o", str);
		return;
	}
	if (strcasecmp(arg0, "devoice") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_do_mode_to_users(conn, channel_name, "-v", str);
		return;
	}
	if (strcasecmp(arg0, "disco") == 0 ||
	  strcasecmp(arg0, "discon") == 0 ||
	  strcasecmp(arg0, "disconnect") == 0) {
		if (conn->reconnect_at) {
			/* MacIRC: waiting to reconnect: not any more */
			conn->reconnect_at = 0;
			conn->user_quit = true;
			chatter_printf(conn->chatter, conn, NULL,
			  "$B***$0 Not reconnecting");
			return;
		}
		irc_quit_with_message(conn, str);
		return;
	}
	if (strcasecmp(arg0, "join") == 0) {
		if (channel_name == NULL)
			goto not_enough_params;
		/*
		 * If we're already in this channel, we won't get any response
		 * from the server to switch channels.
		 */
		if ((channel = irc_find_channel(conn, channel_name)))
			/* this won't actually create, it'll just switch for us */
			irc_create_channel(conn, channel_name);
		else
			irc_printf(conn, "JOIN %s%s%s\r\n", channel_name,
			  (str ? " " : ""), (str ? str : ""));
		return;
	}
	if (strcasecmp(arg0, "dcc") == 0) {
		/* MacIRC: /dcc send|chat|get|close (dcc.c) */
		dcc_command(conn, str);
		return;
	}
	if (strcasecmp(arg0, "me") == 0) {
		if (str == NULL)
			goto not_enough_params;
		if (query_nick == NULL && channel == NULL)
			goto not_in_channel;
		chatter_printf(conn->chatter, conn,
		  channel ? channel->name : query_nick,
		  "$o* %s$/ %s",
		  conn->nick, str);
		irc_printf(conn, "PRIVMSG %s :\1ACTION %s\1\r\n",
		  channel ? channel->name : query_nick, str);
		return;
	}
	if (strcasecmp(arg0, "mode") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_printf(conn, "MODE %s%s%s\r\n", channel_name, (str ? " " : ""),
		  (str ? str : ""));
		return;
	}
	if (strcasecmp(arg0, "monitor") == 0) {
		if (str == NULL)
			goto not_enough_params;
		irc_printf(conn, "MONITOR %s\r\n", str);
		return;
	}
	if (strcasecmp(arg0, "msg") == 0) {
		arg1 = strsep(&str, " ");
		if (arg1 == NULL || str == NULL)
			goto not_enough_params;
		if ((tab = chatter_find_tab(conn->chatter, conn, NULL)))
			tab->ignore_activity = true;
		chatter_printf(conn->chatter, conn, NULL,
		  "$o$B[$0msg$B($0%s$B)]$0$/ %s",
		  arg1, str);
		if (tab)
			tab->ignore_activity = false;
		irc_printf(conn, "PRIVMSG %s :%s\r\n", arg1, str);
		return;
	}
	if (strcasecmp(arg0, "nick") == 0) {
		if (str == NULL)
			goto not_enough_params;
		irc_printf(conn, "NICK %s\r\n", str);
		return;
	}
	if (strcasecmp(arg0, "op") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_do_mode_to_users(conn, channel_name, "+o", str);
		return;
	}
	if (strcasecmp(arg0, "part") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_printf(conn, "PART %s%s%s\r\n", channel_name,
		  (str ? " :" : ""), (str ? str : ""));
		return;
	}
	if (strcasecmp(arg0, "query") == 0) {
		if (str == NULL)
			goto not_enough_params;
		chatter_add_tab(conn->chatter, NULL, conn, NULL, str);
		return;
	}
	if (strcasecmp(arg0, "topic") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		if (str)
			irc_printf(conn, "TOPIC %s :%s\r\n", channel_name, str);
		else
			irc_printf(conn, "TOPIC %s\r\n", channel_name);
		return;
	}
	if (strcasecmp(arg0, "umode") == 0) {
		irc_printf(conn, "MODE %s%s%s\r\n", conn->nick, (str ? " :" : ""),
		  (str ? str : ""));
		return;
	}
	if (strcasecmp(arg0, "voice") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_do_mode_to_users(conn, channel_name, "+v", str);
		return;
	}
	if (strcasecmp(arg0, "who") == 0) {
		if (channel_name == NULL)
			goto not_in_channel;
		irc_printf(conn, "WHO %s\r\n", channel_name);
		return;
	}
	if (strcasecmp(arg0, "whois") == 0) {
		if (str == NULL)
			goto not_enough_params;
		irc_note_reply_to(conn, channel, query_nick);
		irc_printf(conn, "WHOIS %s\r\n", str);
		return;
	}

	chatter_printf(conn->chatter, conn, NULL,
	  "unrecognized command \"$B%s$0\"",
	  arg0);
	return;

not_enough_params:
	chatter_printf(conn->chatter, conn, channel ? channel->name : NULL,
	  "$B*!*$0 Not enough parameters given");
	return;
not_connected:
	chatter_printf(conn->chatter, conn, channel ? channel->name : NULL,
	  "$B*!*$0 Not connected");
	return;
not_in_channel:
	chatter_printf(conn->chatter, conn, NULL,
	  "$B*!*$0 Cannot send (not in a channel)");
	return;
}

struct irc_channel *
irc_create_channel(struct irc_connection *conn, char *channame)
{
	struct irc_channel *channel, *tchannel;
	short n;
	
	SLIST_FOREACH(channel, &conn->channels_list, list) {
		if (strcasecmp(channel->name, channame) == 0)
			return channel;
	}
	
	channel = xmalloczero(sizeof(struct irc_channel));
	if (channel == NULL)
		panic("Out of memory for new channel");
	SLIST_APPEND(&conn->channels_list, channel, irc_channel, list);
	channel->connection = conn;
	strlcpy(channel->name, channame, sizeof(channel->name));
	channel->chatter = conn->chatter;
	{
		/* MacIRC: in windows mode the channel gets its own window */
		struct chatter_tab *tab = chatter_add_tab(conn->chatter, NULL,
		  conn, channel, NULL);
		if (tab != NULL)
			channel->chatter = tab->chatter;
	}

	irc_printf(conn, "MODE %s\r\n", channel->name);

	return channel;
}

/* MacIRC: File > Settings' "Commands after connecting", separated by ; */
static void
irc_run_autoexec(struct irc_connection *conn)
{
	char buf[sizeof(settings.autoexec)], *p, *cmd;

	strlcpy(buf, settings.autoexec, sizeof(buf));
	p = buf;
	while ((cmd = strsep(&p, ";")) != NULL) {
		while (*cmd == ' ')
			cmd++;
		if (*cmd == '\0')
			continue;
		irc_process_input(conn, NULL, NULL, cmd);
	}
}

/* MacIRC: the farewell message for quitting MacIRC (File > Quit or
   /quit), for every connection */
char irc_farewell[200];

void
irc_quit_with_message(struct irc_connection *conn, char *str)
{
	if (conn->sent_quit)
		return;			/* MacIRC: once (irc_quit_all) */
	conn->sent_quit = true;
	conn->user_quit = true;		/* MacIRC: not a drop: no reconnecting */
	conn->reconnect_at = 0;
	if (str == NULL && irc_farewell[0])
		str = irc_farewell;
	if (str == NULL && settings.quit_msg[0])
		str = settings.quit_msg;	/* MacIRC: File > Settings */
	if (str)
		irc_printf(conn, "QUIT :%s\r\n", str);
	else
		irc_printf(conn, "QUIT :%s %s on a %s\r\n",
		  PROGRAM_NAME, get_version(false), gestalt_machine_type());
}

/* MacIRC: quitting Mac#IRC: QUIT (with the farewell) to every server
   first, so closing the channel windows afterwards doesn't send PARTs */
void
irc_quit_all(void)
{
	struct irc_connection *conn;

	SLIST_FOREACH(conn, &irc_connections_list, list)
		if (conn->state == IRC_STATE_CONNECTED)
			irc_quit_with_message(conn, NULL);
}

bool
irc_ask_farewell(void)
{
	struct irc_connection *conn;
	char text[sizeof(irc_farewell)];
	bool connected = false;

	SLIST_FOREACH(conn, &irc_connections_list, list)
		if (conn->state == IRC_STATE_CONNECTED)
			connected = true;
	if (!settings.ask_quit || !connected)
		return true;
	if (settings.quit_msg[0])
		strlcpy(text, settings.quit_msg, sizeof(text));
	else
		snprintf(text, sizeof(text), "%s %s on a %s", PROGRAM_NAME,
		  get_version(false), gestalt_machine_type());
	if (!ask_text("Quit", "Farewell message:", text, sizeof(text)))
		return false;
	strlcpy(irc_farewell, text[0] ? text : " ", sizeof(irc_farewell));
	return true;
}

void
irc_part_channel(struct irc_connection *conn, struct irc_channel *channel)
{
	if (conn->state >= IRC_STATE_CONNECTED && !conn->sent_quit)
		irc_printf(conn, "PART %s\r\n", channel->name);
}

void
irc_dealloc_channel(struct irc_channel *channel)
{
	struct irc_connection *conn = channel->connection;
	struct chatter *chatter = channel->chatter;
	struct chatter_tab *tab;

	if ((tab = chatter_find_tab(chatter, conn, channel->name))) {
		/* clear channel first so close_tab doesn't try to part */
		tab->channel = NULL;
		chatter_close_tab(chatter, tab);
	}
	
	if (channel->nicks)
		xfree(&channel->nicks);

	SLIST_REMOVE(&conn->channels_list, channel, irc_channel, list);
	
	xfree(&channel);
}

void
irc_buffer_names(struct irc_channel *channel, char *line)
{
	size_t len, s;
	
	len = strlen(line);
	
	if (channel->nicks_buf_len + len >= channel->nicks_buf_size) {
		s = (IRC_MAX_MSG_SIZE * 5) + 1;
		channel->nicks_buf = xrealloc(channel->nicks_buf,
		  channel->nicks_buf_size + s);
		if (channel->nicks_buf == NULL)
			panic("Out of memory allocating %ld+%ld bytes for more nicks",
			  channel->nicks_buf_size, s);
		channel->nicks_buf_size += s;
	}
	
	if (channel->nicks_buf_len) {
		channel->nicks_buf[channel->nicks_buf_len] = ' ';
		channel->nicks_buf_len++;
	}
	
	memcpy(channel->nicks_buf + channel->nicks_buf_len, line, len);
	channel->nicks_buf_len += len;
	channel->nicks_buf[channel->nicks_buf_len] = '\0';
}

void
irc_parse_buffered_names(struct irc_channel *channel)
{
	char *nick, *tline;
	short flags, count, r;
	long start = Ticks;
	
	if (channel->nicks_size)
		memset(&channel->nicks, 0,
		  sizeof(struct irc_channel_nick) * channel->nicks_size);
	
	channel->nnicks = 0;
	
	/* get a count of nicks to pass as a hint to malloc */
	count = 1;
	for (tline = channel->nicks_buf; *tline != '\0'; tline++)
		if (*tline == ' ')
			count++;
	
	for (tline = channel->nicks_buf; tline != NULL; ) {
		nick = strsep(&tline, " ");
		
		if (nick[0] == '\0')
			/* some servers send a trailing space */
			break;
		/* MacIRC: the server's rank symbols, any number of them (with
		   multi-prefix, "@+nick") */
		flags = 0;
		while (nick[0] &&
		  (r = irc_rank_of(channel->connection, nick[0], true)) >= 0) {
			flags |= irc_rank_bit(channel->connection, r);
			nick++;
		}
			
		irc_add_nick_to_channel(channel, nick, flags, count);
	}
	
	xfree(&channel->nicks_buf);
	channel->nicks_buf_size = 0;
	channel->nicks_buf_len = 0;
}

void
irc_add_nick_to_channel(struct irc_channel *channel, char *nick,
  short flags, short count_hint)
{
	struct irc_channel_nick *anick, *cnick, *pnick;
	size_t new_size;
	short aidx, cidx, ret;
	
	if (channel->nnicks >= channel->nicks_size) {
		if (count_hint < 10)
			count_hint = 10;
		new_size = channel->nicks_size + count_hint;
		/* 15% buffer */
		new_size += ((new_size * 100) / 666);
		
		channel->nicks_size = new_size;
		channel->nicks = xreallocarray(channel->nicks,
		  sizeof(struct irc_channel_nick), channel->nicks_size);
		if (channel->nicks == NULL)
			panic("Out of memory for %ld nicks (%ld bytes)",
			  channel->nnicks,
			  sizeof(struct irc_channel_nick) * channel->nicks_size);
		memset(&channel->nicks[channel->nnicks], 0,
		  sizeof(struct irc_channel_nick) *
		  (channel->nicks_size - channel->nnicks));
		aidx = channel->nnicks;
	} else {
		if (channel->nicks[channel->nnicks].nick[0] == '\0')
			aidx = channel->nnicks;
		else {
			/* find an open slot */
			for (aidx = 0; aidx < channel->nicks_size; aidx++) {
				if (channel->nicks[aidx].nick[0] == '\0')
					break;
			}
		}
	}
	
	if (aidx >= channel->nicks_size)
		panic("irc_add_nick_to_channel overflow");

	channel->nnicks++;
	anick = &channel->nicks[aidx];
	strlcpy(anick->nick, nick, sizeof(anick->nick));
	anick->flags = flags;
	
	if (channel->nnicks == 1) {
		anick->next_nick = -1;
		channel->first_nick = 0;
		cidx = 0;
	} else {
		/* sort it in the right place by flags descending, then by nick */
		cnick = &channel->nicks[channel->first_nick];
		pnick = NULL;
		cidx = 0;
		while (cnick) {
			if (cnick->nick[0] == '\0')
				ret = 1;
			else if (cnick->flags == anick->flags)
				ret = strcasecmp(anick->nick, cnick->nick);
			else if (anick->flags > cnick->flags)
				ret = -1;
			else
				ret = 1;
				
			if (ret <= 0) {
				/* new nick goes before this one */
				if (pnick) {
					anick->next_nick = pnick->next_nick;
					pnick->next_nick = aidx;
				} else {
					anick->next_nick = channel->first_nick;
					channel->first_nick = aidx;
				}
				break;
			}

			cidx++;
			
			if (cnick->next_nick == -1) {
				/* end of the line */
				cnick->next_nick = aidx;
				anick->next_nick = -1;
				break;
			}
			
			pnick = cnick;
			cnick = &channel->nicks[cnick->next_nick];
		}
	}
	
	if (!channel->nicks_buf_size)
		chatter_insert_to_nick_list(channel->chatter, channel, anick,
		  cidx);
}

void
irc_remove_nick_from_channel(struct irc_channel *channel, char *nick)
{
	struct irc_channel_nick *cnick, *pnick;
	short cidx;
	
	if (channel->first_nick == -1)
		return;
		
	pnick = NULL;
	cnick = &channel->nicks[channel->first_nick];
	cidx = 0;
	while (cnick) {
		if (strcmp(cnick->nick, nick) != 0) {
			pnick = cnick;
			cidx++;
			if (cnick->next_nick == -1)
				return;
			cnick = &channel->nicks[cnick->next_nick];
			continue;
		}
		
		/* connect the nick that pointed to this one and the one we point to */
		if (pnick)
			pnick->next_nick = cnick->next_nick;
		else
			channel->first_nick = cnick->next_nick;

		channel->nnicks--;
		cnick->nick[0] = '\0';
		chatter_remove_from_nick_list(channel->chatter, channel,
		  cnick, cidx);
		return;
	}
}

bool
irc_nick_is_in_channel(struct irc_channel *channel, char *nick)
{
	struct irc_channel_nick *cnick, *pnick;
	
	if (channel->first_nick == -1)
		return false;
		
	pnick = NULL;
	cnick = &channel->nicks[channel->first_nick];
	while (cnick) {
		if (strcmp(cnick->nick, nick) == 0)
			return true;
			
		pnick = cnick;
		if (cnick->next_nick == -1)
			break;
		cnick = &channel->nicks[cnick->next_nick];
	}
	
	return false;
}

void
irc_change_user_nick(struct irc_connection *conn,
  struct irc_channel *channel, struct irc_user *user, char *nick)
{
	struct irc_channel_nick *cnick;
	short n, flags;
	
	if (channel && channel->first_nick > -1) {
		/* preserve flags */
		cnick = &channel->nicks[channel->first_nick];
		while (cnick) {
			if (strcmp(cnick->nick, user->nick) == 0) {
				flags = cnick->flags;
				break;
			}
			if (cnick->next_nick == -1)
				break;
			cnick = &channel->nicks[cnick->next_nick];
		}
		
		irc_remove_nick_from_channel(channel, user->nick);
		irc_add_nick_to_channel(channel, nick, flags, 0);
	}

	if (strcasecmp(conn->nick, user->nick) == 0) {
		xfree(&conn->nick);
		conn->nick_len = strlen(nick);
		conn->nick = xstrdup(nick);
		if (conn->nick == NULL)
			panic("Out of memory changing nick");
		chatter_update_titlebar(conn->chatter);
	}
}

bool
irc_parse_channel_mode_change(struct irc_channel *channel, char *mode,
  char *args)
{
	size_t len;
	struct irc_channel_nick *cnick;
	char *user;
	short n, j, flags;
	bool add = false;
	bool others = false;
	
	len = strlen(mode);
	
	/* mode:"+mvo-vo" args:"nick1 nick2 nick3 nick4" */
	/* MacIRC: the ranks and which modes take arguments are the server's
	   (005), so "+bo mask nick" gives the nick to the o */
	struct irc_connection *conn = channel->connection;
	short r;

	for (n = 0; n < len; n++) {
		switch (mode[n]) {
		case '+':
			add = true;
			continue;
		case '-':
			add = false;
			continue;
		}
		r = irc_rank_of(conn, mode[n], false);
		user = NULL;
		if (irc_mode_takes_arg(conn, mode[n], add)) {
			user = strsep(&args, " ");
			if (user == NULL)
				user = args;
		}
		if (r < 0) {
			/* some other channel mode */
			others = true;
			continue;
		}
		if (user == NULL)
			continue;

		cnick = &channel->nicks[channel->first_nick];
		while (cnick && channel->nnicks) {
			if (strcmp(cnick->nick, user) != 0) {
				if (cnick->next_nick == -1)
					break;
				cnick = &channel->nicks[cnick->next_nick];
				continue;
			}

			flags = cnick->flags;
			if (add)
				flags |= irc_rank_bit(conn, r);
			else
				flags &= ~irc_rank_bit(conn, r);

			irc_remove_nick_from_channel(channel, cnick->nick);
			/* cnick is probably invalid now */
			irc_add_nick_to_channel(channel, user, flags, 0);
			break;
		}
	}
	
	return others;
}

void
irc_do_mode_to_users(struct irc_connection *conn, char *channel_name,
  char *mode, char *nicks)
{
#define MAX_MODES_AT_ONCE 4
	/* assume we can only do 4 at a time */
	char modes[(2 * MAX_MODES_AT_ONCE) + 1];
	char mnicks[((member_size(struct irc_user, nick) + 1) *
	  MAX_MODES_AT_ONCE) + 1];
	char *nick;
	short count;
	
	/* TODO: support +b by looking up user in nick table for hostmask */

	modes[0] = '\0';
	mnicks[0] = '\0';
	count = 0;
	
	while (nicks != NULL) {
		strlcat(modes, mode, sizeof(modes));
		
		nick = strsep(&nicks, " ");
		strlcat(mnicks, nick, sizeof(mnicks));
		count++;
		
		if (nicks != NULL && count != MAX_MODES_AT_ONCE)
			strlcat(mnicks, " ", sizeof(mnicks));
		
		if (nicks == NULL || count == 4) {
			irc_printf(conn, "MODE %s %s %s\r\n", channel_name, modes,
			  mnicks);
			mnicks[0] = '\0';
			modes[0] = '\0';
			count = 0;
		}
	}
}