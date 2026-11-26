/*
 * MacIRC: DCC file transfers and chats, and the DCC Transfers window.
 *
 * DCC connects two IRC programs directly. The usual offer is
 *   DCC SEND <file> <ip> <port> <size>      (the sender listens)
 * which works when the sender can be reached. Behind a home router it
 * can't, so "passive" (reverse) DCC turns it around:
 *   DCC SEND <file> 0 0 <size> <token>      (please listen; I'll connect)
 * and the receiver answers with its own address, port and the token.
 * DCC CHAT works the same way, with "chat" in place of the file and size.
 *
 * Received files go in the "MacIRC Downloads" folder next to MacIRC;
 * MacBinary (.bin) files are unpacked there. Sent files that have a
 * resource fork go as MacBinary, so they arrive whole on another Mac.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <Processes.h>
#include <StandardFile.h>
#include "chatter.h"
#include "irc.h"
#include "tcp.h"
#include "settings.h"
#include "inputline.h"
#include "dcc.h"

size_t irc_printf(struct irc_connection *conn, const char *format, ...);
#include "util.h"
#include "winpos.h"

#define MAX_DCC		16
#define DCC_BUF		8192		/* a read or a send at a time */
#define TCP_BUF		16384		/* MacTCP's buffer per connection */
#define ROW_H		34
#define BTN_H		20
#define LISTEN_SECS	300		/* how long a listen waits */
#define ASK_NICK_DLOG	143

enum { T_GET, T_SEND, T_CHAT_IN, T_CHAT_OUT };
enum { S_OFFERED,		/* an offer to us, waiting to be accepted */
	S_WAITING,		/* our passive offer; waiting for their answer */
	S_LISTENING,		/* waiting for them to connect to us */
	S_CONNECTING,		/* connecting to them */
	S_ACTIVE,		/* transferring or chatting */
	S_FLUSHING,		/* sent everything; waiting for it to arrive */
	S_DONE, S_FAILED, S_CANCELLED };

struct dcc {
	bool used;
	short type, state;
	struct irc_connection *conn;
	char nick[32];
	char name[64];		/* the file name offered (or "chat") */
	char status[80];	/* why it failed, or where it went */
	unsigned long size, done, acked;
	unsigned long ip;
	unsigned short port;
	long token;		/* passive DCC's, or -1 */
	unsigned long started, listen_until;
	StreamPtr stream;
	Ptr tcp_buf;
	TCPiopb open_pb;
	bool open_pending;
	/* files */
	FSSpec spec;
	short data_ref, rsrc_ref;
	bool macbinary;		/* sending as MacBinary */
	unsigned char mb_header[128];
	unsigned long dlen, rlen;
	/* chats */
	char line[512];
	short linelen;
};

static struct {
	struct focusable *focusable;
	WindowPtr win;
	ControlHandle accept, cancel, clear, send, chat, sb;
	short selected;
	short top;
} dw;

static struct dcc dccs[MAX_DCC];
static long next_token = 1;
static Ptr io_buf;

static void dw_redraw(void);

/* --- small helpers ------------------------------------------------------ */

static void
pstr(Str255 out, const char *s)
{
	out[0] = strlen(s) > 255 ? 255 : strlen(s);
	memcpy(out + 1, s, out[0]);
}

static void
say(struct dcc *d, const char *fmt, const char *a)
{
	if (d->conn && d->conn->chatter)
		chatter_printf(d->conn->chatter, d->conn, NULL, fmt, d->nick, a);
}

static void
fmt_size(char *out, size_t len, unsigned long n)
{
	if (n < 1024)
		snprintf(out, len, "%lu bytes", n);
	else if (n < 1024L * 1024)
		snprintf(out, len, "%lu KB", (n + 512) / 1024);
	else
		snprintf(out, len, "%lu.%lu MB", n / (1024L * 1024),
		  (n % (1024L * 1024)) * 10 / (1024L * 1024));
}

static struct dcc *
dcc_new(short type, struct irc_connection *conn, const char *nick)
{
	short i;

	for (i = 0; i < MAX_DCC; i++) {
		if (!dccs[i].used) {
			memset(&dccs[i], 0, sizeof(dccs[i]));
			dccs[i].used = true;
			dccs[i].type = type;
			dccs[i].conn = conn;
			dccs[i].token = -1;
			dccs[i].data_ref = dccs[i].rsrc_ref = -1;
			strlcpy(dccs[i].nick, nick, sizeof(dccs[i].nick));
			return &dccs[i];
		}
	}
	/* full: reuse the oldest finished one */
	for (i = 0; i < MAX_DCC; i++) {
		if (dccs[i].state >= S_DONE) {
			dccs[i].used = false;
			return dcc_new(type, conn, nick);
		}
	}
	return NULL;
}

static bool
is_file(struct dcc *d)
{
	return d->type == T_GET || d->type == T_SEND;
}

static bool
is_chat(struct dcc *d)
{
	return d->type == T_CHAT_IN || d->type == T_CHAT_OUT;
}

/* the DCC chat window's name for a nick */
static void
chat_tab(struct dcc *d, char *out, size_t len)
{
	snprintf(out, len, "=%s", d->nick);
}

static void
close_stream(struct dcc *d, bool graceful)
{
	TCPiopb pb;

	if (d->stream == 0)
		return;
	if (graceful)
		_TCPClose(&pb, d->stream, NULL, NULL, false);
	_TCPAbort(&pb, d->stream, NULL, NULL, false);
	_TCPRelease(&pb, d->stream, NULL, NULL, false);
	d->stream = 0;
	if (d->tcp_buf) {
		DisposePtr(d->tcp_buf);
		d->tcp_buf = NULL;
	}
}

static void
close_files(struct dcc *d)
{
	if (d->data_ref != -1) {
		FSClose(d->data_ref);
		d->data_ref = -1;
	}
	if (d->rsrc_ref != -1) {
		FSClose(d->rsrc_ref);
		d->rsrc_ref = -1;
	}
}

static void
finish(struct dcc *d, short state, const char *status)
{
	char tab[40];

	close_stream(d, state == S_DONE);
	close_files(d);
	d->state = state;
	if (status)
		strlcpy(d->status, status, sizeof(d->status));
	if (is_chat(d) && d->conn && d->conn->chatter) {
		chat_tab(d, tab, sizeof(tab));
		if (chatter_find_tab(d->conn->chatter, d->conn, tab))
			chatter_printf(d->conn->chatter, d->conn, tab,
			  "$B***$0 DCC chat with %s ended", d->nick);
	}
	dw_redraw();
}

static bool
new_stream(struct dcc *d)
{
	TCPiopb pb;

	d->tcp_buf = NewPtr(TCP_BUF);
	if (d->tcp_buf == NULL)
		return false;
	if (_TCPCreate(&pb, &d->stream, d->tcp_buf, TCP_BUF, NULL, NULL,
	  NULL, false) != noErr) {
		DisposePtr(d->tcp_buf);
		d->tcp_buf = NULL;
		d->stream = 0;
		return false;
	}
	return true;
}

/* starts connecting to d->ip:d->port without waiting */
static void
start_connect(struct dcc *d)
{
	ip_addr local_ip = 0;
	tcp_port local_port = 0;

	if (!new_stream(d)) {
		finish(d, S_FAILED, "Out of memory");
		return;
	}
	d->state = S_CONNECTING;
	d->open_pending = true;
	_TCPActiveOpen(&d->open_pb, d->stream, d->ip, d->port, &local_ip,
	  &local_port, NULL, NULL, true);
	dw_redraw();
}

/* starts listening on a port of our own without waiting; d->port is set */
static bool
start_listen(struct dcc *d)
{
	tcp_port port;

	if (!new_stream(d)) {
		finish(d, S_FAILED, "Out of memory");
		return false;
	}
	/* a port in the dynamic range; MacTCP's own choice isn't reported
	   until a connection arrives */
	port = 49200 + (TickCount() % 15000);
	d->port = port;
	d->state = S_LISTENING;
	d->open_pending = true;
	d->listen_until = TickCount() + LISTEN_SECS * 60L;
	_TCPPassiveOpen(&d->open_pb, d->stream, NULL, NULL, NULL, &port, NULL,
	  NULL, true);
	dw_redraw();
	return true;
}

static unsigned long
our_ip(void)
{
	ip_addr ip = 0;
	long mask;

	_TCPGetOurIP(&ip, &mask);
	return ip;
}

/* --- files -------------------------------------------------------------- */

/* the "MacIRC Downloads" folder next to MacIRC (made if needed) */
static bool
downloads_folder(short *vref, long *dirid)
{
	ProcessSerialNumber psn = { 0, kCurrentProcess };
	ProcessInfoRec info;
	FSSpec app;
	CInfoPBRec pb;
	long newdir;

	memset(&info, 0, sizeof(info));
	info.processInfoLength = sizeof(info);
	info.processAppSpec = &app;
	if (GetProcessInformation(&psn, &info) != noErr)
		return false;
	memset(&pb, 0, sizeof(pb));
	pb.dirInfo.ioNamePtr = (StringPtr)"\pMacIRC Downloads";
	pb.dirInfo.ioVRefNum = app.vRefNum;
	pb.dirInfo.ioDrDirID = app.parID;
	if (PBGetCatInfoSync(&pb) != noErr) {
		if (DirCreate(app.vRefNum, app.parID, "\pMacIRC Downloads",
		  &newdir) != noErr)
			return false;
		*vref = app.vRefNum;
		*dirid = newdir;
		return true;
	}
	*vref = app.vRefNum;
	*dirid = pb.dirInfo.ioDrDirID;
	return true;
}

/* a Mac file name from an offered one: no colons, at most 31 characters,
   and not already used ("name 2", "name 3"...) */
static void
unique_spec(short vref, long dirid, const char *want, FSSpec *spec)
{
	char base[32], name[40];
	Str255 p;
	short n;
	size_t i;

	strlcpy(base, want[0] ? want : "download", sizeof(base));
	for (i = 0; base[i]; i++)
		if (base[i] == ':')
			base[i] = '-';
	for (n = 1; n < 100; n++) {
		if (n == 1)
			strlcpy(name, base, sizeof(name));
		else {
			char shorter[28];
			strlcpy(shorter, base, sizeof(shorter));
			snprintf(name, sizeof(name), "%s %d", shorter, n);
		}
		name[31] = '\0';
		pstr(p, name);
		if (FSMakeFSSpec(vref, dirid, p, spec) == fnfErr)
			return;
	}
}

static bool
ends_with(const char *s, const char *end)
{
	size_t a = strlen(s), b = strlen(end);
	return a >= b && strcasecmp(s + a - b, end) == 0;
}

/* a type and creator for a received file, from its extension */
static void
guess_type(const char *name, OSType *type, OSType *creator)
{
	*type = '????';
	*creator = '????';
	if (ends_with(name, ".txt") || ends_with(name, ".text")) {
		*type = 'TEXT';
		*creator = 'ttxt';
	} else if (ends_with(name, ".sit")) {
		*type = 'SIT!';
		*creator = 'SIT!';
	} else if (ends_with(name, ".hqx")) {
		*type = 'TEXT';
		*creator = 'SITx';
	} else if (ends_with(name, ".jpg") || ends_with(name, ".jpeg")) {
		*type = 'JPEG';
		*creator = 'ogle';
	} else if (ends_with(name, ".gif")) {
		*type = 'GIFf';
		*creator = 'ogle';
	} else if (ends_with(name, ".zip")) {
		*type = 'ZIP ';
		*creator = 'SITx';
	}
}

/* CRC-16/XMODEM, as MacBinary II uses for its header */
static unsigned short
crc16(const unsigned char *p, short len)
{
	unsigned short crc = 0;
	short i;

	while (len--) {
		crc ^= (unsigned short)*p++ << 8;
		for (i = 0; i < 8; i++)
			crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
	}
	return crc;
}

static unsigned long
be32(const unsigned char *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
	    ((unsigned long)p[2] << 8) | p[3];
}

static void
put32(unsigned char *p, unsigned long v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

static bool
macbinary_ok(const unsigned char *h, unsigned long total)
{
	unsigned long dl = be32(h + 83), rl = be32(h + 87);

	if (h[0] != 0 || h[74] != 0 || h[1] < 1 || h[1] > 63)
		return false;
	if (128 + ((dl + 127) & ~127UL) + rl > total + 128)
		return false;
	if (h[82] == 0 && crc16(h, 124) == ((h[124] << 8) | h[125]))
		return true;		/* MacBinary II/III */
	return h[82] == 0 && h[122] == 0 && h[123] == 0;	/* MacBinary I */
}

/* copies len bytes from one open file to another */
static OSErr
copy_bytes(short from, short to, unsigned long len)
{
	long n;
	OSErr err = noErr;

	while (len > 0 && err == noErr) {
		n = len > DCC_BUF ? DCC_BUF : len;
		err = FSRead(from, &n, io_buf);
		if (err == noErr || err == eofErr)
			err = FSWrite(to, &n, io_buf);
		len -= n;
		if (n == 0)
			break;
	}
	return err;
}

/* unpacks a received MacBinary file next to it; true if it was one */
static bool
unpack_macbinary(struct dcc *d)
{
	unsigned char h[128];
	long n = 128;
	short ref, out;
	FSSpec spec;
	FInfo fi;
	char name[64];
	unsigned long dl, rl;

	if (FSpOpenDF(&d->spec, fsRdPerm, &ref) != noErr)
		return false;
	if (FSRead(ref, &n, h) != noErr || n != 128 ||
	    !macbinary_ok(h, d->size)) {
		FSClose(ref);
		return false;
	}
	dl = be32(h + 83);
	rl = be32(h + 87);
	memcpy(name, h + 2, h[1]);
	name[h[1]] = '\0';
	unique_spec(d->spec.vRefNum, d->spec.parID, name, &spec);
	if (FSpCreate(&spec, be32(h + 69), be32(h + 65), smSystemScript) !=
	    noErr) {
		FSClose(ref);
		return false;
	}
	/* the data fork, then the resource fork (after padding) */
	if (dl && FSpOpenDF(&spec, fsWrPerm, &out) == noErr) {
		SetFPos(ref, fsFromStart, 128);
		copy_bytes(ref, out, dl);
		FSClose(out);
	}
	if (rl && FSpOpenRF(&spec, fsWrPerm, &out) == noErr) {
		SetFPos(ref, fsFromStart, 128 + ((dl + 127) & ~127UL));
		copy_bytes(ref, out, rl);
		FSClose(out);
	}
	FSClose(ref);
	if (FSpGetFInfo(&spec, &fi) == noErr) {
		fi.fdFlags = ((unsigned short)h[73] << 8 | h[101]) &
		    ~(kIsOnDesk | kHasBeenInited | kIsInvisible);
		fi.fdFlags &= ~0x0001;		/* "on desk" */
		FSpSetFInfo(&spec, &fi);
	}
	FSpDelete(&d->spec);
	d->spec = spec;
	return true;
}

/* prepares a file for sending: as MacBinary if it has a resource fork */
static bool
open_for_send(struct dcc *d)
{
	FInfo fi;
	long dl = 0, rl = 0;
	unsigned short crc;
	unsigned long now;
	CInfoPBRec pb;
	Str63 name;

	if (FSpOpenDF(&d->spec, fsRdPerm, &d->data_ref) != noErr)
		d->data_ref = -1;
	if (FSpOpenRF(&d->spec, fsRdPerm, &d->rsrc_ref) != noErr)
		d->rsrc_ref = -1;
	if (d->data_ref != -1)
		GetEOF(d->data_ref, &dl);
	if (d->rsrc_ref != -1)
		GetEOF(d->rsrc_ref, &rl);
	d->dlen = dl;
	d->rlen = rl;
	d->macbinary = rl > 0;
	if (!d->macbinary) {
		d->size = dl;
		return d->data_ref != -1;
	}

	/* the MacBinary II header */
	FSpGetFInfo(&d->spec, &fi);
	memset(d->mb_header, 0, sizeof(d->mb_header));
	d->mb_header[1] = d->spec.name[0] > 63 ? 63 : d->spec.name[0];
	memcpy(d->mb_header + 2, d->spec.name + 1, d->mb_header[1]);
	put32(d->mb_header + 65, fi.fdType);
	put32(d->mb_header + 69, fi.fdCreator);
	d->mb_header[73] = fi.fdFlags >> 8;
	d->mb_header[101] = fi.fdFlags & 0xFF;
	put32(d->mb_header + 83, dl);
	put32(d->mb_header + 87, rl);
	memset(&pb, 0, sizeof(pb));
	memcpy(name, d->spec.name, d->spec.name[0] + 1);
	pb.hFileInfo.ioNamePtr = name;
	pb.hFileInfo.ioVRefNum = d->spec.vRefNum;
	pb.hFileInfo.ioDirID = d->spec.parID;
	GetDateTime(&now);
	if (PBGetCatInfoSync(&pb) == noErr) {
		put32(d->mb_header + 91, pb.hFileInfo.ioFlCrDat);
		put32(d->mb_header + 95, pb.hFileInfo.ioFlMdDat);
	} else {
		put32(d->mb_header + 91, now);
		put32(d->mb_header + 95, now);
	}
	d->mb_header[122] = 129;
	d->mb_header[123] = 129;
	crc = crc16(d->mb_header, 124);
	d->mb_header[124] = crc >> 8;
	d->mb_header[125] = crc & 0xFF;
	d->size = 128 + ((dl + 127) & ~127UL) + ((rl + 127) & ~127UL);
	return true;
}

/* the next bytes to send, from byte offset d->done (MacBinary is built
   as it goes: header, data fork, padding, resource fork, padding) */
static long
read_for_send(struct dcc *d, Ptr buf, long want)
{
	unsigned long pos = d->done, dpad, end;
	long n, got = 0;

	if (!d->macbinary) {
		n = want;
		SetFPos(d->data_ref, fsFromStart, pos);
		FSRead(d->data_ref, &n, buf);
		return n;
	}
	dpad = (d->dlen + 127) & ~127UL;
	while (got < want && pos < d->size) {
		if (pos < 128) {
			n = 128 - pos;
			if (n > want - got)
				n = want - got;
			memcpy(buf + got, d->mb_header + pos, n);
		} else if (pos < 128 + dpad) {
			end = 128 + dpad;
			n = end - pos;
			if (n > want - got)
				n = want - got;
			if (pos - 128 < d->dlen) {
				long r = d->dlen - (pos - 128);
				if (r > n)
					r = n;
				SetFPos(d->data_ref, fsFromStart, pos - 128);
				FSRead(d->data_ref, &r, buf + got);
				if (r < n)
					memset(buf + got + r, 0, n - r);
			} else
				memset(buf + got, 0, n);
		} else {
			unsigned long rpos = pos - 128 - dpad;
			end = d->size;
			n = end - pos;
			if (n > want - got)
				n = want - got;
			if (rpos < d->rlen) {
				long r = d->rlen - rpos;
				if (r > n)
					r = n;
				SetFPos(d->rsrc_ref, fsFromStart, rpos);
				FSRead(d->rsrc_ref, &r, buf + got);
				if (r < n)
					memset(buf + got + r, 0, n - r);
			} else
				memset(buf + got, 0, n);
		}
		got += n;
		pos += n;
	}
	return got;
}

/* --- the connection's work, each idle ----------------------------------- */

static bool
tcp_send(struct dcc *d, const void *buf, unsigned short len)
{
	wdsEntry wds[2];
	TCPiopb pb;

	memset(wds, 0, sizeof(wds));
	wds[0].ptr = (Ptr)buf;
	wds[0].length = len;
	return _TCPSend(&pb, d->stream, wds, NULL, NULL, false) == noErr;
}

/* how much has arrived (and whether the other end is still there) */
static unsigned short
tcp_unread(struct dcc *d, bool *open)
{
	TCPiopb pb;
	struct TCPStatusPB st;

	if (_TCPStatus(&pb, d->stream, &st, NULL, NULL, false) != noErr) {
		*open = false;
		return 0;
	}
	*open = st.connectionState == ConnectionStateEstablished;
	return st.amtUnreadData;
}

static void
connected(struct dcc *d)
{
	char tab[40];
	struct chatter_tab *t;
	short vref;
	long dirid;
	OSType type, creator;

	d->state = S_ACTIVE;
	d->started = TickCount();
	if (d->type == T_GET) {
		if (!downloads_folder(&vref, &dirid)) {
			finish(d, S_FAILED, "Can't make the MacIRC Downloads folder");
			return;
		}
		unique_spec(vref, dirid, d->name, &d->spec);
		guess_type(d->name, &type, &creator);
		if (FSpCreate(&d->spec, creator, type, smSystemScript) != noErr ||
		    FSpOpenDF(&d->spec, fsWrPerm, &d->data_ref) != noErr) {
			finish(d, S_FAILED, "Can't create the file");
			return;
		}
	} else if (is_chat(d)) {
		chat_tab(d, tab, sizeof(tab));
		t = chatter_find_tab(d->conn->chatter, d->conn, tab);
		if (t == NULL)
			chatter_add_tab(d->conn->chatter, NULL, d->conn, NULL, tab);
		chatter_printf(d->conn->chatter, d->conn, tab,
		  "$B***$0 DCC chat with %s: you're connected directly "
		  "(not through the server)", d->nick);
	}
	say(d, "$B***$0 DCC with %s: connected (%s)", d->name);
	dw_redraw();
}

static void
work_get(struct dcc *d)
{
	bool open;
	unsigned short avail;
	unsigned short rlen;
	long n;
	TCPiopb pb;
	unsigned char ack[4];
	short rounds;

	for (rounds = 0; rounds < 8; rounds++) {
		avail = tcp_unread(d, &open);
		if (avail == 0)
			break;
		rlen = avail > DCC_BUF ? DCC_BUF : avail;
		if (_TCPRcv(&pb, d->stream, io_buf, &rlen, NULL, NULL,
		  false) != noErr) {
			finish(d, S_FAILED, "The connection failed");
			return;
		}
		n = rlen;
		if (FSWrite(d->data_ref, &n, io_buf) != noErr) {
			finish(d, S_FAILED, "Couldn't write (is the disk full?)");
			return;
		}
		d->done += rlen;
		put32(ack, d->done);	/* the total so far, as DCC expects */
		tcp_send(d, ack, 4);
	}
	if (d->size && d->done >= d->size) {
		char where[80];
		close_files(d);
		if (ends_with(d->name, ".bin") && unpack_macbinary(d))
			snprintf(where, sizeof(where), "Unpacked to \"%.*s\"",
			  d->spec.name[0], d->spec.name + 1);
		else
			snprintf(where, sizeof(where), "Saved as \"%.*s\"",
			  d->spec.name[0], d->spec.name + 1);
		finish(d, S_DONE, where);
		say(d, "$B***$0 DCC from %s finished: %s", where);
		return;
	}
	(void)tcp_unread(d, &open);
	if (!open && tcp_unread(d, &open) == 0) {
		if (d->size == 0) {
			finish(d, S_DONE, "Saved");
		} else
			finish(d, S_FAILED, "The sender closed the connection early");
	}
}

static void
work_send(struct dcc *d)
{
	bool open;
	unsigned short avail, rlen;
	TCPiopb pb;
	long n;
	short rounds;
	unsigned char ack[4];

	/* read their acknowledgements (the total they've received) */
	while ((avail = tcp_unread(d, &open)) >= 4) {
		rlen = avail > 512 ? 512 : (avail & ~3);
		if (_TCPRcv(&pb, d->stream, io_buf, &rlen, NULL, NULL,
		  false) != noErr)
			break;
		if (rlen >= 4) {
			memcpy(ack, io_buf + rlen - 4, 4);
			d->acked = be32(ack);
		}
	}
	if (d->state == S_FLUSHING) {
		if (d->acked >= d->size || !open) {
			finish(d, S_DONE, "Sent");
			say(d, "$B***$0 DCC to %s finished: %s", d->name);
		}
		return;
	}
	if (!open) {
		finish(d, S_FAILED, "The receiver closed the connection");
		return;
	}
	for (rounds = 0; rounds < 4 && d->done < d->size; rounds++) {
		n = read_for_send(d, io_buf, DCC_BUF);
		if (n <= 0)
			break;
		if (!tcp_send(d, io_buf, n)) {
			finish(d, S_FAILED, "The connection failed");
			return;
		}
		d->done += n;
	}
	if (d->done >= d->size)
		d->state = S_FLUSHING;
}

static void
work_chat(struct dcc *d)
{
	bool open;
	unsigned short avail, rlen, i;
	TCPiopb pb;
	char tab[40];

	chat_tab(d, tab, sizeof(tab));
	while ((avail = tcp_unread(d, &open)) > 0) {
		rlen = avail > 512 ? 512 : avail;
		if (_TCPRcv(&pb, d->stream, io_buf, &rlen, NULL, NULL,
		  false) != noErr)
			break;
		for (i = 0; i < rlen; i++) {
			char c = io_buf[i];
			if (c == '\n' || d->linelen >= (short)sizeof(d->line) - 1) {
				d->line[d->linelen] = '\0';
				if (d->linelen && d->line[d->linelen - 1] == '\r')
					d->line[d->linelen - 1] = '\0';
				if (strncmp(d->line, "\1ACTION ", 8) == 0) {
					d->line[strlen(d->line) - 1] = '\0';
					chatter_printf(d->conn->chatter, d->conn, tab,
					  "$p* $k%s$c$/ %s", d->nick, d->line + 8);
				} else
					chatter_printf(d->conn->chatter, d->conn, tab,
					  "$p<$k%s$c>$/ %s", d->nick, d->line);
				d->linelen = 0;
			} else
				d->line[d->linelen++] = c;
		}
	}
	if (!open)
		finish(d, S_DONE, "Ended");
}

static void
dcc_work(struct dcc *d)
{
	short r;

	if (d->state == S_CONNECTING || d->state == S_LISTENING) {
		if (d->state == S_LISTENING && TickCount() > d->listen_until) {
			finish(d, S_FAILED, "Nobody connected");
			return;
		}
		r = d->open_pb.ioResult;
		if (r > 0)
			return;		/* still waiting */
		d->open_pending = false;
		if (r != noErr) {
			finish(d, S_FAILED, d->state == S_LISTENING ?
			  "Nobody connected" : "Couldn't connect to them");
			return;
		}
		if (d->type == T_SEND && !open_for_send(d)) {
			finish(d, S_FAILED, "Can't read the file");
			return;
		}
		connected(d);
		return;
	}
	if (d->state != S_ACTIVE && d->state != S_FLUSHING)
		return;
	switch (d->type) {
	case T_GET:
		work_get(d);
		break;
	case T_SEND:
		work_send(d);
		break;
	default:
		work_chat(d);
	}
}

/* --- offers -------------------------------------------------------------- */

static void
ctcp(struct dcc *d, const char *fmt, ...)
{
	char body[300];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(body, sizeof(body), fmt, ap);
	va_end(ap);
	if (d->conn && d->conn->state == IRC_STATE_CONNECTED)
		irc_printf(d->conn, "PRIVMSG %s :\1%s\1\r\n", d->nick, body);
}

/* the file name as it goes in an offer: spaces made underscores */
static void
offer_name(struct dcc *d, char *out, size_t len)
{
	size_t i;

	strlcpy(out, d->name, len);
	for (i = 0; out[i]; i++)
		if (out[i] == ' ')
			out[i] = '_';
}

static void
accept_offer(struct dcc *d)
{
	char name[64];

	if (d->state != S_OFFERED)
		return;
	if (d->port != 0) {
		start_connect(d);
		return;
	}
	/* they asked us to listen (they're behind a router) */
	if (!start_listen(d))
		return;
	if (d->type == T_GET) {
		offer_name(d, name, sizeof(name));
		ctcp(d, "DCC SEND %s %lu %u %lu %ld", name, our_ip(), d->port,
		  d->size, d->token);
	} else
		ctcp(d, "DCC CHAT chat %lu %u %ld", our_ip(), d->port, d->token);
}

static void
cancel_dcc(struct dcc *d)
{
	if (d->state >= S_DONE)
		return;
	if (d->open_pending) {
		/* aborting the stream completes the pending open */
		close_stream(d, false);
		d->open_pending = false;
	}
	finish(d, S_CANCELLED, "Cancelled");
}

/* "a.b.c.d" or a decimal number */
static unsigned long
parse_ip(const char *s)
{
	unsigned long a, b, c, e;

	if (strchr(s, '.')) {
		if (sscanf(s, "%lu.%lu.%lu.%lu", &a, &b, &c, &e) == 4)
			return (a << 24) | (b << 16) | (c << 8) | e;
		return 0;
	}
	return strtoul(s, NULL, 10);
}

bool
dcc_ctcp(struct irc_connection *conn, const char *nick, char *body)
{
	char *p = body + 4, *name, *ip, *port, *size, *token;
	struct dcc *d;
	bool send;
	short i;
	char sz[24];

	if (strncmp(body, "DCC ", 4) != 0)
		return false;
	send = strncasecmp(p, "SEND ", 5) == 0;
	if (!send && strncasecmp(p, "CHAT ", 5) != 0) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 %s asked for DCC %s (MacIRC does SEND and CHAT)",
		  nick, p);
		return true;
	}
	p += 5;
	/* the name: "quoted with spaces" or one word */
	if (*p == '"') {
		name = ++p;
		while (*p && *p != '"')
			p++;
		if (*p)
			*p++ = '\0';
		while (*p == ' ')
			p++;
	} else
		name = strsep(&p, " ");
	ip = p ? strsep(&p, " ") : NULL;
	port = p ? strsep(&p, " ") : NULL;
	size = (send && p) ? strsep(&p, " ") : NULL;
	token = p ? strsep(&p, " ") : NULL;
	if (name == NULL || ip == NULL || port == NULL)
		return true;
	if (strchr(ip, ':')) {
		chatter_printf(conn->chatter, conn, NULL,
		  "$B*!*$0 %s offered a DCC over IPv6, which MacTCP can't do",
		  nick);
		return true;
	}

	/* an answer to our passive offer: connect to them */
	if (token && atoi(port) != 0) {
		long t = atol(token);
		for (i = 0; i < MAX_DCC; i++) {
			d = &dccs[i];
			if (d->used && d->state == S_WAITING && d->token == t &&
			    strcasecmp(d->nick, nick) == 0) {
				d->ip = parse_ip(ip);
				d->port = atoi(port);
				start_connect(d);
				return true;
			}
		}
	}

	d = dcc_new(send ? T_GET : T_CHAT_IN, conn, nick);
	if (d == NULL)
		return true;
	strlcpy(d->name, send ? name : "chat", sizeof(d->name));
	d->ip = parse_ip(ip);
	d->port = atoi(port);
	d->size = size ? strtoul(size, NULL, 10) : 0;
	d->token = token ? atol(token) : -1;
	d->state = S_OFFERED;
	if (send) {
		fmt_size(sz, sizeof(sz), d->size);
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 %s offers you the file $B%s$0 (%s): see Window > "
		  "DCC Transfers", nick, d->name, sz);
	} else
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 %s wants to DCC chat: see Window > DCC Transfers",
		  nick);
	dcc_show();
	if (send && settings.dcc_auto)
		accept_offer(d);
	dw_redraw();
	return true;
}

static void
offer_file(struct irc_connection *conn, const char *nick, FSSpec *spec)
{
	struct dcc *d = dcc_new(T_SEND, conn, nick);
	char name[64], sz[24];

	if (d == NULL)
		return;
	d->spec = *spec;
	if (!open_for_send(d)) {
		finish(d, S_FAILED, "Can't read the file");
		return;
	}
	snprintf(d->name, sizeof(d->name), "%.*s%s", spec->name[0],
	  spec->name + 1, d->macbinary ? ".bin" : "");
	offer_name(d, name, sizeof(name));
	fmt_size(sz, sizeof(sz), d->size);
	if (settings.dcc_passive) {
		d->token = next_token++;
		d->state = S_WAITING;
		ctcp(d, "DCC SEND %s 0 0 %lu %ld", name, d->size, d->token);
	} else {
		close_files(d);		/* reopened when they connect */
		if (!start_listen(d))
			return;
		ctcp(d, "DCC SEND %s %lu %u %lu", name, our_ip(), d->port,
		  d->size);
	}
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0 Offered $B%s$0 (%s) to %s", d->name, sz, nick);
	dcc_show();
	dw_redraw();
}

static void
offer_chat(struct irc_connection *conn, const char *nick)
{
	struct dcc *d = dcc_new(T_CHAT_OUT, conn, nick);

	if (d == NULL)
		return;
	strlcpy(d->name, "chat", sizeof(d->name));
	if (settings.dcc_passive) {
		d->token = next_token++;
		d->state = S_WAITING;
		ctcp(d, "DCC CHAT chat 0 0 %ld", d->token);
	} else {
		if (!start_listen(d))
			return;
		ctcp(d, "DCC CHAT chat %lu %u", our_ip(), d->port);
	}
	chatter_printf(conn->chatter, conn, NULL,
	  "$B***$0 Asked %s for a DCC chat", nick);
	dcc_show();
	dw_redraw();
}

/* asks for a nickname; false if cancelled */
static bool
ask_nick(const char *prompt, char *nick, size_t len)
{
	DialogPtr d;
	short hit, type;
	Handle h;
	Rect r;
	Str255 p;
	ModalFilterUPP filter = NewModalFilterUPP(ModalDialogFilter);
	bool ok = false;

	pstr(p, prompt);
	ParamText(p, "\p", "\p", "\p");
	d = GetNewDialog(ASK_NICK_DLOG, NULL, (WindowPtr)-1);
	if (d == NULL)
		return false;
	GetDialogItem(d, 4, &type, &h, &r);
	pstr(p, nick);
	SetDialogItemText(h, p);
	SelectDialogItemText(d, 4, 0, 32767);
	SetDialogDefaultItem(d, 1);
	SetDialogCancelItem(d, 2);
	ShowWindow(d);
	for (;;) {
		ModalDialog(filter, &hit);
		if (hit == 2 || hit == -1)
			break;
		if (hit == 1) {
			GetDialogItemText(h, p);
			if (p[0] == 0 || p[0] >= len)
				continue;
			memcpy(nick, p + 1, p[0]);
			nick[p[0]] = '\0';
			ok = strchr(nick, ' ') == NULL;
			if (ok)
				break;
		}
	}
	DisposeDialog(d);
	DisposeModalFilterUPP(filter);
	return ok;
}

/* the front window's connection, and a nick to suggest (a private chat's
   person) */
static struct irc_connection *
front_conn(char *nick, size_t len)
{
	struct chatter *c = inputline_target();

	if (nick)
		nick[0] = '\0';
	if (c == NULL || c->current_tab == NULL)
		return NULL;
	if (nick && c->current_tab->query_nick[0] &&
	    c->current_tab->query_nick[0] != '=')
		strlcpy(nick, c->current_tab->query_nick, len);
	return c->current_tab->conn;
}

static void
choose_and_send(struct irc_connection *conn, const char *nick)
{
	StandardFileReply reply;

	StandardGetFile(NULL, -1, NULL, &reply);
	if (reply.sfGood)
		offer_file(conn, nick, &reply.sfFile);
}

void
dcc_command(struct irc_connection *conn, char *args)
{
	char *sub = args ? strsep(&args, " ") : NULL;
	char *nick = args ? strsep(&args, " ") : NULL;
	short i;

	if (sub == NULL || sub[0] == '\0') {
		dcc_show();
		return;
	}
	if (strcasecmp(sub, "send") == 0 && nick && nick[0]) {
		choose_and_send(conn, nick);
		return;
	}
	if (strcasecmp(sub, "chat") == 0 && nick && nick[0]) {
		offer_chat(conn, nick);
		return;
	}
	if (strcasecmp(sub, "get") == 0 || strcasecmp(sub, "accept") == 0) {
		/* the newest offer (from nick, if given) */
		for (i = MAX_DCC - 1; i >= 0; i--)
			if (dccs[i].used && dccs[i].state == S_OFFERED &&
			    (nick == NULL || strcasecmp(nick, dccs[i].nick) == 0)) {
				accept_offer(&dccs[i]);
				return;
			}
		chatter_printf(conn->chatter, conn, NULL,
		  "$B***$0 No DCC offers waiting");
		return;
	}
	if (strcasecmp(sub, "close") == 0) {
		for (i = 0; i < MAX_DCC; i++)
			if (dccs[i].used && (nick == NULL ||
			    strcasecmp(nick, dccs[i].nick) == 0))
				cancel_dcc(&dccs[i]);
		return;
	}
	chatter_printf(conn->chatter, conn, NULL, "$B***$0 Usage: /dcc send "
	  "<nick>, /dcc chat <nick>, /dcc get [nick], /dcc close [nick]");
}

bool
dcc_chat_say(struct irc_connection *conn, const char *tabnick,
  const char *text)
{
	short i;
	struct dcc *d;
	char line[520];
	size_t len;

	if (tabnick[0] != '=')
		return false;
	for (i = 0; i < MAX_DCC; i++) {
		d = &dccs[i];
		if (d->used && is_chat(d) && d->state == S_ACTIVE &&
		    d->conn == conn && strcasecmp(d->nick, tabnick + 1) == 0) {
			if (strncasecmp(text, "/me ", 4) == 0) {
				len = snprintf(line, sizeof(line), "\1ACTION %s\1\n",
				  text + 4);
				chatter_printf(conn->chatter, conn, (char *)tabnick,
				  "$o* %s$/ %s", conn->nick, text + 4);
			} else {
				len = snprintf(line, sizeof(line), "%s\n", text);
				chatter_printf(conn->chatter, conn, (char *)tabnick,
				  "$o<%s>$/ %s", conn->nick, text);
			}
			if (len > sizeof(line) - 1)
				len = sizeof(line) - 1;
			tcp_send(d, line, len);
			return true;
		}
	}
	chatter_printf(conn->chatter, conn, (char *)tabnick,
	  "$B*!*$0 This DCC chat isn't connected");
	return true;
}

/* --- the DCC Transfers window ------------------------------------------- */

static short
row_count(void)
{
	short i, n = 0;

	for (i = 0; i < MAX_DCC; i++)
		if (dccs[i].used)
			n++;
	return n;
}

/* the n'th shown transfer (newest first) */
static struct dcc *
row(short n)
{
	short i;

	for (i = MAX_DCC - 1; i >= 0; i--)
		if (dccs[i].used && n-- == 0)
			return &dccs[i];
	return NULL;
}

static Rect
list_rect(void)
{
	Rect r = dw.win->portRect;
	r.right -= 15;
	r.bottom -= BTN_H + 16;
	return r;
}

static void
describe(struct dcc *d, char *line1, char *line2, size_t len)
{
	char a[24], b[24];
	unsigned long secs, rate;

	switch (d->type) {
	case T_GET:
		snprintf(line1, len, "%s from %s", d->name, d->nick);
		break;
	case T_SEND:
		snprintf(line1, len, "%s to %s", d->name, d->nick);
		break;
	default:
		snprintf(line1, len, "Chat with %s", d->nick);
	}
	switch (d->state) {
	case S_OFFERED:
		fmt_size(a, sizeof(a), d->size);
		if (is_file(d))
			snprintf(line2, len, "Offered (%s): click Accept", a);
		else
			snprintf(line2, len, "Offered: click Accept");
		break;
	case S_WAITING:
		snprintf(line2, len, "Waiting for %s to accept", d->nick);
		break;
	case S_LISTENING:
		snprintf(line2, len, "Waiting for %s to connect", d->nick);
		break;
	case S_CONNECTING:
		snprintf(line2, len, "Connecting...");
		break;
	case S_ACTIVE:
	case S_FLUSHING:
		if (is_chat(d)) {
			snprintf(line2, len, "Connected: type in its window");
			break;
		}
		secs = (TickCount() - d->started) / 60;
		rate = secs ? d->done / secs : 0;
		fmt_size(a, sizeof(a), d->done);
		fmt_size(b, sizeof(b), d->size);
		snprintf(line2, len, "%s of %s, %lu.%lu KB/s", a, b,
		  rate / 1024, (rate % 1024) * 10 / 1024);
		break;
	default:
		strlcpy(line2, d->status, len);
	}
}

static void
draw_rows(void)
{
	Rect lr = list_rect(), r, bar;
	short n, total = row_count();
	struct dcc *d;
	char l1[100], l2[100];
	RGBColor fill = { 0x3333, 0x6666, 0xCCCC }, black = { 0, 0, 0 },
	    grey = { 0x6666, 0x6666, 0x6666 };

	EraseRect(&lr);
	TextFont(geneva);
	TextSize(9);
	for (n = dw.top; n < total; n++) {
		d = row(n);
		SetRect(&r, lr.left, lr.top + (n - dw.top) * ROW_H, lr.right,
		  lr.top + (n - dw.top + 1) * ROW_H);
		if (r.top >= lr.bottom)
			break;
		describe(d, l1, l2, sizeof(l1));
		TextFace(bold);
		MoveTo(r.left + 6, r.top + 12);
		DrawText(l1, 0, strlen(l1));
		TextFace(0);
		if (is_file(d) && (d->state == S_ACTIVE ||
		    d->state == S_FLUSHING) && d->size) {
			SetRect(&bar, r.left + 6, r.top + 17, r.left + 126,
			  r.top + 27);
			FrameRect(&bar);
			InsetRect(&bar, 1, 1);
			bar.right = bar.left + (long)(bar.right - bar.left) *
			    (d->done > d->size ? d->size : d->done) / d->size;
			RGBForeColor(&fill);
			PaintRect(&bar);
			RGBForeColor(&black);
			MoveTo(r.left + 134, r.top + 26);
		} else
			MoveTo(r.left + 6, r.top + 26);
		RGBForeColor(&grey);
		DrawText(l2, 0, strlen(l2));
		RGBForeColor(&black);
		MoveTo(r.left, r.bottom - 1);
		LineTo(r.right, r.bottom - 1);
		if (n == dw.selected)
			InvertRect(&r);
	}
	if (total == 0) {
		MoveTo(lr.left + 8, lr.top + 16);
		DrawString("\pNo transfers. Use Send File... or Chat...");
	}
	TextFont(systemFont);
	TextSize(12);
}

static void
dw_buttons(void)
{
	struct dcc *d = dw.selected >= 0 ? row(dw.selected) : NULL;
	short max;

	HiliteControl(dw.accept, d && d->state == S_OFFERED ? 0 : 255);
	HiliteControl(dw.cancel, d && d->state < S_DONE ? 0 : 255);
	max = row_count() - (list_rect().bottom - list_rect().top) / ROW_H;
	if (max < 0)
		max = 0;
	SetControlMaximum(dw.sb, max);
	if (dw.top > max)
		dw.top = max;
	SetControlValue(dw.sb, dw.top);
}

static void
dw_redraw(void)
{
	GrafPtr old;

	if (dw.win == NULL || !dw.focusable->visible)
		return;
	GetPort(&old);
	SetPort(dw.win);
	if (dw.selected >= row_count())
		dw.selected = -1;
	dw_buttons();
	draw_rows();
	SetPort(old);
}

static void
dw_layout(void)
{
	Rect p = dw.win->portRect;
	short y = p.bottom - BTN_H - 8, x = 8;

	MoveControl(dw.accept, x, y);
	MoveControl(dw.cancel, x += 70, y);
	MoveControl(dw.clear, x += 70, y);
	MoveControl(dw.send, x += 70, y);
	MoveControl(dw.chat, x += 96, y);
	MoveControl(dw.sb, p.right - 15, -1);
	SizeControl(dw.sb, 16, list_rect().bottom + 2);
}

static void
dw_update(struct focusable *f, EventRecord *e)
{
	Rect r = dw.win->portRect;
	RgnHandle clip = NewRgn();

	(void)f;
	if (e->what == activateEvt)
		return;
	EraseRect(&r);
	if (dw.selected >= row_count())
		dw.selected = -1;
	dw_buttons();		/* Accept and Cancel follow the selection */
	DrawControls(dw.win);
	draw_rows();
	MoveTo(0, list_rect().bottom);
	LineTo(r.right, list_rect().bottom);
	GetClip(clip);
	r.left = r.right - 15;
	r.top = r.bottom - 15;
	ClipRect(&r);
	DrawGrowIcon(dw.win);
	SetClip(clip);
	DisposeRgn(clip);
}

static void
dw_resize(struct focusable *f, EventRecord *e)
{
	Rect limits;
	long size;

	(void)f;
	SetRect(&limits, 420, 140, screenBits.bounds.right,
	  screenBits.bounds.bottom);
	size = GrowWindow(dw.win, e->where, &limits);
	if (size == 0)
		return;
	SetPort(dw.win);
	SizeWindow(dw.win, LoWord(size), HiWord(size), true);
	dw_layout();
	EraseRect(&dw.win->portRect);
	InvalRect(&dw.win->portRect);
}

static void
dw_mouse_down(struct focusable *f, EventRecord *e)
{
	Point p = e->where;
	ControlHandle c;
	Rect lr;
	short part;
	char nick[32];
	struct irc_connection *conn;
	struct dcc *d;

	(void)f;
	SetPort(dw.win);
	GlobalToLocal(&p);
	lr = list_rect();
	if (PtInRect(p, &lr)) {
		dw.selected = dw.top + (p.v - lr.top) / ROW_H;
		if (dw.selected >= row_count())
			dw.selected = -1;
		dw_redraw();
		return;
	}
	part = FindControl(p, dw.win, &c);
	if (part == 0)
		return;
	if (c == dw.sb) {
		TrackControl(c, p, NULL);
		dw.top = GetControlValue(c);
		dw_redraw();
		return;
	}
	if (!TrackControl(c, p, NULL))
		return;
	d = dw.selected >= 0 ? row(dw.selected) : NULL;
	if (c == dw.accept && d)
		accept_offer(d);
	else if (c == dw.cancel && d)
		cancel_dcc(d);
	else if (c == dw.clear) {
		short i;
		for (i = 0; i < MAX_DCC; i++)
			if (dccs[i].used && dccs[i].state >= S_DONE)
				dccs[i].used = false;
		dw.selected = -1;
	} else if (c == dw.send || c == dw.chat) {
		conn = front_conn(nick, sizeof(nick));
		if (conn == NULL || conn->state != IRC_STATE_CONNECTED) {
			warn("Connect to a server first (DCC offers go through "
			  "the server).");
			return;
		}
		if (!ask_nick(c == dw.send ? "Send a file to (nickname):" :
		    "DCC chat with (nickname):", nick, sizeof(nick)))
			return;
		if (c == dw.send)
			choose_and_send(conn, nick);
		else
			offer_chat(conn, nick);
	}
	dw_redraw();
}

static void
dw_idle(struct focusable *f, EventRecord *e)
{
	static unsigned long last_draw;
	short i;
	bool busy = false;

	(void)f;
	(void)e;
	for (i = 0; i < MAX_DCC; i++) {
		if (dccs[i].used && dccs[i].state < S_DONE) {
			dcc_work(&dccs[i]);
			busy = true;
		}
	}
	/* the progress, twice a second */
	if (busy && TickCount() - last_draw > 30) {
		last_draw = TickCount();
		dw_redraw();
	}
}

static short
dw_wait_type(struct focusable *f)
{
	short i;

	(void)f;
	for (i = 0; i < MAX_DCC; i++)
		if (dccs[i].used && (dccs[i].state == S_ACTIVE ||
		    dccs[i].state == S_FLUSHING || dccs[i].state == S_CONNECTING))
			return WAIT_TYPE_URGENT;
	return dw.focusable->visible ? WAIT_TYPE_FOREGROUND :
	    WAIT_TYPE_BACKGROUND;
}

static bool
dw_close(struct focusable *f)
{
	(void)f;
	winpos_remember("dcc", dw.win);
	focusable_hide(dw.focusable);	/* transfers carry on */
	return false;
}

static void
dw_atexit(struct focusable *f)
{
	(void)f;
	dcc_atexit();
}

static bool
dw_quit(struct focusable *f)
{
	(void)f;
	winpos_remember("dcc", dw.win);
	return true;
}

void
dcc_atexit(void)
{
	short i;

	for (i = 0; i < MAX_DCC; i++)
		if (dccs[i].used && dccs[i].state < S_DONE) {
			close_stream(&dccs[i], false);
			close_files(&dccs[i]);
		}
}

void
dcc_init(void)
{
	Rect bounds, r;

	io_buf = NewPtr(DCC_BUF);
	dw.focusable = xmalloczero(sizeof(struct focusable));
	if (dw.focusable == NULL || io_buf == NULL)
		return;
	SetRect(&bounds, 60, 80, 560, 300);
	winpos_get("dcc", &bounds);		/* where it was */
	dw.win = NewWindow(0L, &bounds, "\pDCC Transfers", false,
	  documentProc, (WindowPtr)-1L, true, 0);
	if (dw.win == NULL)
		return;
	SetPort(dw.win);
	SetRect(&r, 0, 0, 62, BTN_H);
	dw.accept = NewControl(dw.win, &r, "\pAccept", true, 0, 0, 1,
	  pushButProc, 0);
	dw.cancel = NewControl(dw.win, &r, "\pCancel", true, 0, 0, 1,
	  pushButProc, 0);
	dw.clear = NewControl(dw.win, &r, "\pClear", true, 0, 0, 1,
	  pushButProc, 0);
	SetRect(&r, 0, 0, 88, BTN_H);
	dw.send = NewControl(dw.win, &r, "\pSend File...", true, 0, 0, 1,
	  pushButProc, 0);
	SetRect(&r, 0, 0, 62, BTN_H);
	dw.chat = NewControl(dw.win, &r, "\pChat...", true, 0, 0, 1,
	  pushButProc, 0);
	SetRect(&r, 0, 0, 16, 50);
	dw.sb = NewControl(dw.win, &r, "\p", true, 0, 0, 0, scrollBarProc, 0);
	dw_layout();
	dw.selected = -1;

	dw.focusable->win = dw.win;
	dw.focusable->cookie = &dw;
	dw.focusable->update = dw_update;
	dw.focusable->mouse_down = dw_mouse_down;
	dw.focusable->key_down = inputline_key;
	dw.focusable->idle = dw_idle;
	dw.focusable->wait_type = dw_wait_type;
	dw.focusable->resize = dw_resize;
	dw.focusable->close = dw_close;
	dw.focusable->quit = dw_quit;
	dw.focusable->atexit = dw_atexit;
	dw.focusable->visible = false;
	focusable_add(dw.focusable);
}

void
dcc_show(void)
{
	if (dw.win == NULL)
		return;
	focusable_show(dw.focusable);
	dw_redraw();
}
