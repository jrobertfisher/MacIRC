/*
 * MacIRC: the Connections window (Window > Connections): each server
 * connection, its state and nick, with buttons to connect to another
 * server, disconnect, reconnect, or bring its server window forward.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <string.h>
#include <LowMem.h>
#include "stdint.h"
#include "conns.h"
#include "chatter.h"
#include "irc.h"
#include "focusable.h"
#include "inputline.h"
#include "winpos.h"
#include "util.h"

#define ROW_H		32
#define BTN_H		20

void show_connect_dialog(void);		/* main.c */

static struct {
	struct focusable *focusable;
	WindowPtr win;
	ControlHandle connect, disconnect, reconnect, show;
	short selected;
	bool color;			/* a color window (Color QuickDraw) */
	unsigned long last_draw;
	char last_state[200];		/* to redraw only when it changes */
} cw;

static short
row_count(void)
{
	struct irc_connection *c;
	short n = 0;

	SLIST_FOREACH(c, &irc_connections_list, list)
		n++;
	return n;
}

static struct irc_connection *
row(short n)
{
	struct irc_connection *c;

	SLIST_FOREACH(c, &irc_connections_list, list)
		if (n-- == 0)
			return c;
	return NULL;
}

static Rect
list_rect(void)
{
	Rect r = cw.win->portRect;

	r.bottom -= BTN_H + 16;
	return r;
}

static void
describe(struct irc_connection *c, char *l1, char *l2, size_t len)
{
	short nchan = 0;
	struct irc_channel *ch;

	SLIST_FOREACH(ch, &c->channels_list, list)
		nchan++;
	snprintf(l1, len, "%s:%d%s", c->hostname, c->port,
	  c->use_tls ? " (secure)" : "");
	switch (c->state) {
	case IRC_STATE_CONNECTED:
		snprintf(l2, len, "Connected as %s%s, in %d channel%s", c->nick,
		  c->oper ? " (operator)" : "", nchan, nchan == 1 ? "" : "s");
		break;
	case IRC_STATE_UNREGISTERED:
		snprintf(l2, len, "Logging in as %s...", c->nick);
		break;
	case IRC_STATE_TLS_HANDSHAKE:
		snprintf(l2, len, c->tls_waiting ?
		  "Waiting for you to check its certificate" :
		  "Starting a secure connection...");
		break;
	case IRC_STATE_CONNECTING:	/* MacIRC */
		snprintf(l2, len, "Connecting...");
		break;
	case IRC_STATE_RESOLVING:
		snprintf(l2, len, "Looking up the server...");
		break;
	default:
		snprintf(l2, len, c->reconnect_at ?
		  "Disconnected, will reconnect" : "Disconnected");
	}
}

/* a summary of every row, to tell when the window needs redrawing */
static void
state_key(char *out, size_t size)
{
	struct irc_connection *c;
	char l1[100], l2[100];

	out[0] = '\0';
	SLIST_FOREACH(c, &irc_connections_list, list) {
		describe(c, l1, l2, sizeof(l1));
		strlcat(out, l2, size);
		strlcat(out, "|", size);
	}
}

static void
draw_rows(void)
{
	Rect lr = list_rect(), r;
	short n, total = row_count();
	struct irc_connection *c;
	char l1[100], l2[100];
	RGBColor black = { 0, 0, 0 }, grey = { 0x6666, 0x6666, 0x6666 },
	    green = { 0x0000, 0x8888, 0x0000 }, amber = { 0xCCCC, 0x8888, 0 },
	    red = { 0xBBBB, 0, 0 }, *dot;
	RGBColor white = { 0xFFFF, 0xFFFF, 0xFFFF },
	    light = { 0xCCCC, 0xCCCC, 0xCCCC }, *ink, *ink2;

	EraseRect(&lr);
	TextFont(geneva);
	TextSize(9);
	for (n = 0; n < total; n++) {
		c = row(n);
		SetRect(&r, lr.left, lr.top + n * ROW_H, lr.right,
		  lr.top + (n + 1) * ROW_H);
		if (r.top >= lr.bottom)
			break;
		describe(c, l1, l2, sizeof(l1));
		ink = &black;
		ink2 = &grey;
		if (n == cw.selected && cw.color) {
			/* the highlight color from the Appearance control panel */
			RGBColor sel;
			LMGetHiliteRGB(&sel);
			RGBForeColor(&sel);
			PaintRect(&r);
			RGBForeColor(&black);
			/* light text on a dark highlight, so the row stays readable */
			if ((long)sel.red * 3 + (long)sel.green * 6 + sel.blue <
			  10L * 0x8000) {
				ink = &white;
				ink2 = &light;
			}
		}
		/* a status light: green connected, amber on the way, red not */
		dot = c->state == IRC_STATE_CONNECTED ? &green :
		  c->state > IRC_STATE_DEAD ? &amber : &red;
		{
			Rect d;
			SetRect(&d, r.left + 8, r.top + 11, r.left + 18,
			  r.top + 21);
			RGBForeColor(dot);
			PaintOval(&d);
			RGBForeColor(&black);
			FrameOval(&d);
		}
		TextFace(bold);
		RGBForeColor(ink);
		MoveTo(r.left + 26, r.top + 13);
		DrawText(l1, 0, strlen(l1));
		TextFace(0);
		RGBForeColor(ink2);
		MoveTo(r.left + 26, r.top + 26);
		DrawText(l2, 0, strlen(l2));
		RGBForeColor(&black);
		MoveTo(r.left, r.bottom - 1);
		LineTo(r.right, r.bottom - 1);
		if (n == cw.selected && !cw.color)
			InvertRect(&r);		/* black and white */
	}
	if (total == 0) {
		MoveTo(lr.left + 8, lr.top + 16);
		DrawString("\pNot connected. Click New... to connect.");
	}
	TextFont(systemFont);
	TextSize(12);
}

static void
cw_buttons(void)
{
	struct irc_connection *c = cw.selected >= 0 ? row(cw.selected) : NULL;

	HiliteControl(cw.disconnect,
	  c && (c->state > IRC_STATE_DEAD || c->reconnect_at) ? 0 : 255);
	HiliteControl(cw.reconnect, c ? 0 : 255);
	HiliteControl(cw.show, c ? 0 : 255);
}

static void
cw_redraw(void)
{
	GrafPtr old;

	if (cw.win == NULL || !cw.focusable->visible)
		return;
	GetPort(&old);
	SetPort(cw.win);
	if (cw.selected >= row_count())
		cw.selected = -1;
	cw_buttons();
	draw_rows();
	SetPort(old);
}

static void
cw_layout(void)
{
	Rect p = cw.win->portRect;
	short y = p.bottom - BTN_H - 8, x = 8;

	MoveControl(cw.connect, x, y);
	MoveControl(cw.disconnect, x += 70, y);
	MoveControl(cw.reconnect, x += 86, y);
	MoveControl(cw.show, x += 86, y);
}

static void
cw_update(struct focusable *f, EventRecord *e)
{
	Rect r = cw.win->portRect;
	RgnHandle clip = NewRgn();

	(void)f;
	if (e->what == activateEvt)
		return;
	EraseRect(&r);
	if (cw.selected >= row_count())
		cw.selected = -1;
	cw_buttons();
	DrawControls(cw.win);
	draw_rows();
	MoveTo(0, list_rect().bottom);
	LineTo(r.right, list_rect().bottom);
	GetClip(clip);
	r.left = r.right - 15;
	r.top = r.bottom - 15;
	ClipRect(&r);
	DrawGrowIcon(cw.win);
	SetClip(clip);
	DisposeRgn(clip);
}

static void
cw_resize(struct focusable *f, EventRecord *e)
{
	Rect limits;
	long size;

	(void)f;
	SetRect(&limits, 340, 110, screenBits.bounds.right,
	  screenBits.bounds.bottom);
	size = GrowWindow(cw.win, e->where, &limits);
	if (size == 0)
		return;
	SetPort(cw.win);
	SizeWindow(cw.win, LoWord(size), HiWord(size), true);
	cw_layout();
	EraseRect(&cw.win->portRect);
	InvalRect(&cw.win->portRect);
}

static void
show_server_window(struct irc_connection *c)
{
	if (c && c->chatter) {
		focusable_show(c->chatter->focusable);
		SelectWindow(c->chatter->win);
	}
}

static void
cw_mouse_down(struct focusable *f, EventRecord *e)
{
	static unsigned long last_click;
	static short last_row = -1;
	Point p = e->where;
	ControlHandle ctl;
	Rect lr;
	struct irc_connection *c;
	GrafPtr old_port;

	(void)f;
	GetPort(&old_port);
	SetPort(cw.win);
	GlobalToLocal(&p);
	lr = list_rect();
	if (PtInRect(p, &lr)) {
		cw.selected = (p.v - lr.top) / ROW_H;
		if (cw.selected >= row_count())
			cw.selected = -1;
		cw_redraw();
		/* a double-click brings its server window forward */
		if (cw.selected >= 0 && cw.selected == last_row &&
		  e->when - last_click <= GetDblTime())
			show_server_window(row(cw.selected));
		last_click = e->when;
		last_row = cw.selected;
		SetPort(old_port);
		return;
	}
	if (FindControl(p, cw.win, &ctl) == 0 || !TrackControl(ctl, p, NULL)) {
		SetPort(old_port);
		return;
	}
	c = cw.selected >= 0 ? row(cw.selected) : NULL;
	if (ctl == cw.connect)
		show_connect_dialog();
	else if (ctl == cw.disconnect && c) {
		char cmd[] = "/disconnect";
		irc_process_input(c, NULL, NULL, cmd);
	} else if (ctl == cw.reconnect && c) {
		char cmd[] = "/reconnect";
		irc_process_input(c, NULL, NULL, cmd);
	} else if (ctl == cw.show && c)
		show_server_window(c);
	cw_redraw();
	SetPort(old_port);
}

static void
cw_idle(struct focusable *f, EventRecord *e)
{
	char key[sizeof(cw.last_state)];

	(void)f;
	(void)e;
	if (!cw.focusable->visible || TickCount() - cw.last_draw < 30)
		return;
	cw.last_draw = TickCount();
	state_key(key, sizeof(key));
	if (strcmp(key, cw.last_state) != 0) {
		strlcpy(cw.last_state, key, sizeof(cw.last_state));
		cw_redraw();
	}
}

static short
cw_wait_type(struct focusable *f)
{
	(void)f;
	return cw.focusable->visible ? WAIT_TYPE_FOREGROUND :
	    WAIT_TYPE_BACKGROUND;
}

static bool
cw_close(struct focusable *f)
{
	(void)f;
	winpos_remember("connections", cw.win);
	focusable_hide(cw.focusable);
	return false;
}

static bool
cw_quit(struct focusable *f)
{
	(void)f;
	winpos_remember("connections", cw.win);
	return true;
}

void
conns_init(void)
{
	Rect bounds, r;

	cw.focusable = xmalloczero(sizeof(struct focusable));
	if (cw.focusable == NULL)
		return;
	center_in_screen(380, 160, true, &bounds);	/* the first time */
	winpos_get("connections", &bounds);
	{
		long qd;
		cw.color = Gestalt(gestaltQuickdrawVersion, &qd) == noErr &&
		  qd >= gestalt8BitQD;
	}
	if (cw.color)
		cw.win = NewCWindow(0L, &bounds, "\pConnections", false,
		  documentProc, (WindowPtr)-1L, true, 0);
	else
		cw.win = NewWindow(0L, &bounds, "\pConnections", false,
		  documentProc, (WindowPtr)-1L, true, 0);
	if (cw.win == NULL)
		return;
	SetPort(cw.win);
	SetRect(&r, 0, 0, 62, BTN_H);
	cw.connect = NewControl(cw.win, &r, "\pNew...", true, 0, 0, 1,
	  pushButProc, 0);
	SetRect(&r, 0, 0, 78, BTN_H);
	cw.disconnect = NewControl(cw.win, &r, "\pDisconnect", true, 0, 0, 1,
	  pushButProc, 0);
	cw.reconnect = NewControl(cw.win, &r, "\pReconnect", true, 0, 0, 1,
	  pushButProc, 0);
	SetRect(&r, 0, 0, 62, BTN_H);
	cw.show = NewControl(cw.win, &r, "\pShow", true, 0, 0, 1,
	  pushButProc, 0);
	cw_layout();
	cw.selected = -1;

	cw.focusable->win = cw.win;
	cw.focusable->cookie = &cw;
	cw.focusable->update = cw_update;
	cw.focusable->mouse_down = cw_mouse_down;
	cw.focusable->key_down = inputline_key;
	cw.focusable->idle = cw_idle;
	cw.focusable->wait_type = cw_wait_type;
	cw.focusable->resize = cw_resize;
	cw.focusable->close = cw_close;
	cw.focusable->quit = cw_quit;
	cw.focusable->visible = false;
	focusable_add(cw.focusable);
}

void
conns_show(void)
{
	if (cw.win == NULL)
		return;
	focusable_show(cw.focusable);
	cw.last_state[0] = '\0';
	cw_redraw();
}
