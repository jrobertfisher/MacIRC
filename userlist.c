/*
 * MacIRC: the user list window. See userlist.h.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <stdio.h>
#include "chatter.h"
#include "irc.h"
#include "inputline.h"
#include "userlist.h"
#include "util.h"
#include "winpos.h"
#include <Balloons.h>

#define UL_WIDTH	190
#define UL_HEIGHT	330
#define UL_ROW		12		/* one nick per row, Geneva 9 */
#define UL_SB		16		/* scroll bar width */
#define UL_MODES_H	18
#define UL_BTN_H	18
#define UL_BTN_ROWS	3

enum { B_OP, B_DEOP, B_KICK, B_BAN, B_BANKICK, B_MSG, B_PING, B_WHOIS,
	B_QUERY, B_COUNT };
static const char *btn_name[B_COUNT] = { "Op", "DeOp", "Kick", "Ban",
	"BanKick", "Msg", "Ping", "Whois", "Query" };
static const bool btn_needs_op[B_COUNT] = { true, true, true, true, true,
	false, false, false, false };

static const char mode_chars[] = "tnipsmlk";

/* Balloon Help (Help > Show Balloons) for the mode switches and buttons */
static const char *mode_help[8] = {
	"t: Topic protected. Only channel ops can change the topic.",
	"n: No outside messages. Only people in the channel can send to it.",
	"i: Invite only. People can join only when invited (/invite).",
	"p: Private. The channel is private.",
	"s: Secret. The channel is hidden from /list and /whois.",
	"m: Moderated. Only ops and voiced users can talk.",
	"l: User limit. At most a set number of people can join.",
	"k: Key. Joining needs a password."
};
static const char *btn_help[B_COUNT] = {
	"Op: make the selected user a channel operator.",
	"DeOp: take channel operator status away from the selected user.",
	"Kick: remove the selected user from the channel.",
	"Ban: stop the selected user from joining the channel.",
	"BanKick: ban the selected user, then kick them out.",
	"Msg: start a private message to the selected user in the Input Line.",
	"Ping: see how long a message takes to reach the selected user and back.",
	"Whois: show who the selected user is and which channels they're in.",
	"Query: open a private chat window with the selected user."
};

static struct {
	struct focusable *focusable;
	WindowPtr win;
	Rect list_r;			/* the nick rows */
	ControlHandle sb;
	ControlHandle btn[B_COUNT];
	Rect mode_r[8];
	struct irc_channel *channel;	/* the channel shown */
	short count;
	short room;			/* rows nicks and flags have room for */
	char (*nicks)[32];		/* the channel's people, in order */
	unsigned char *flags;
	short selected;			/* row, or -1 */
	short top;			/* first row shown */
	bool dirty;
	bool am_op;
	unsigned long last_click;
	short last_click_row;
	short balloon;			/* item whose balloon is showing, or -1 */
	char find[32];			/* typed so far, to find a nick */
	unsigned long find_at;		/* when the last letter was typed */
} ul;

static void ul_update(struct focusable *f, EventRecord *e);
static void ul_mouse_down(struct focusable *f, EventRecord *e);
static void ul_idle(struct focusable *f, EventRecord *e);
static bool ul_quit(struct focusable *f);
static void ul_resize(struct focusable *f, EventRecord *e);
static void ul_key(struct focusable *f, EventRecord *e);

/* places the list, mode switches and buttons for the window's size: the
   buttons (three rows of three) along the bottom, above the size box;
   the mode switches above them; the nick rows fill the rest */
static void
ul_layout(void)
{
	short n, w, h, y, bw;

	w = ul.win->portRect.right;
	h = ul.win->portRect.bottom;
	bw = (w - 8) / 3;
	y = h - 16 - UL_BTN_ROWS * (UL_BTN_H + 3);
	for (n = 0; n < B_COUNT; n++) {
		MoveControl(ul.btn[n], 4 + (n % 3) * bw,
		  y + (n / 3) * (UL_BTN_H + 3));
		SizeControl(ul.btn[n], bw - 3, UL_BTN_H);
	}
	y -= UL_MODES_H + 4;
	for (n = 0; n < 8; n++)
		SetRect(&ul.mode_r[n], 4 + n * ((w - 8) / 8), y,
		  4 + n * ((w - 8) / 8) + (w - 8) / 8 - 2, y + UL_MODES_H);
	SetRect(&ul.list_r, 1, 1, w - UL_SB, y - 4);
	MoveControl(ul.sb, w - UL_SB, -1);
	SizeControl(ul.sb, UL_SB + 1, y - 2);
}

/* the size box alone (DrawGrowIcon also draws scroll bar lines) */
static void
ul_draw_grow(void)
{
	Rect r = ul.win->portRect;
	RgnHandle old = NewRgn();

	GetClip(old);
	r.left = r.right - 15;
	r.top = r.bottom - 15;
	ClipRect(&r);
	DrawGrowIcon(ul.win);
	SetClip(old);
	DisposeRgn(old);
}

static void
ul_resize(struct focusable *f, EventRecord *e)
{
	Rect limits;
	long size;

	(void)f;
	SetRect(&limits, 150, 200, screenBits.bounds.right,
	  screenBits.bounds.bottom);
	size = GrowWindow(ul.win, e->where, &limits);
	if (size == 0)
		return;
	SetPort(ul.win);
	SizeWindow(ul.win, LoWord(size), HiWord(size), true);
	ul_layout();
	EraseRect(&ul.win->portRect);
	InvalRect(&ul.win->portRect);
}

static short
ul_rows_visible(void)
{
	return (ul.list_r.bottom - ul.list_r.top) / UL_ROW;
}

void
userlist_init(void)
{
	Rect bounds, r;
	short n;

	ul.focusable = xmalloczero(sizeof(struct focusable));
	if (ul.focusable == NULL)
		return;
	bounds = screenBits.bounds;
	bounds.right -= 6;
	bounds.left = bounds.right - UL_WIDTH;
	bounds.top += GetMBarHeight() + 24;
	bounds.bottom = bounds.top + UL_HEIGHT;
	winpos_get("users", &bounds);		/* where it was */
	ul.win = NewWindow(0L, &bounds, "\pUsers", true, documentProc,
	  (WindowPtr)-1L, false, 0);
	if (ul.win == NULL)
		return;
	SetPort(ul.win);

	/* the controls; ul_layout() places them */
	SetRect(&r, 0, 0, 10, 10);
	for (n = 0; n < B_COUNT; n++) {
		Str255 t;
		t[0] = strlen(btn_name[n]);
		memcpy(t + 1, btn_name[n], t[0]);
		ul.btn[n] = NewControl(ul.win, &r, t, true, 0, 0, 1,
		  pushButProc, 0);
	}
	ul.sb = NewControl(ul.win, &r, "\p", true, 0, 0, 0, scrollBarProc, 0);
	ul_layout();

	ul.selected = -1;
	ul.balloon = -1;
	ul.focusable->win = ul.win;
	ul.focusable->cookie = &ul;
	ul.focusable->update = ul_update;
	ul.focusable->mouse_down = ul_mouse_down;
	ul.focusable->key_down = ul_key;	/* find a nick, arrows; else the Input Line */
	ul.focusable->idle = ul_idle;
	ul.focusable->resize = ul_resize;
	ul.focusable->quit = ul_quit;
	ul.focusable->visible = true;
	focusable_add(ul.focusable);
	ul.dirty = true;
}

void
userlist_show(bool show)
{
	if (ul.win == NULL)
		return;
	if (show && !ul.focusable->visible)
		focusable_show(ul.focusable);
	else if (!show && ul.focusable->visible)
		focusable_hide(ul.focusable);
}

void
userlist_changed(void)
{
	ul.dirty = true;
}

/* the channel of the front chat window, or NULL */
static struct irc_channel *
ul_target(void)
{
	struct chatter *c = inputline_target();

	if (c && c->current_tab && c->current_tab->channel)
		return c->current_tab->channel;
	return NULL;
}

static void
ul_load(void)
{
	struct irc_channel *ch = ul.channel;
	struct irc_channel_nick *nick;
	char sel[32];

	sel[0] = '\0';
	if (ul.selected >= 0 && ul.selected < ul.count)
		strlcpy(sel, ul.nicks[ul.selected], sizeof(sel));
	ul.count = 0;
	ul.selected = -1;
	ul.am_op = false;
	if (ch == NULL || ch->nicks == NULL || ch->nnicks == 0)
		return;
	if (ch->nnicks > ul.room) {
		/* room for everyone (and some joining), however many */
		short room = ch->nnicks > 30000 ? 30000 : ch->nnicks + 64;
		if (ul.nicks)
			xfree(&ul.nicks);
		if (ul.flags)
			xfree(&ul.flags);
		ul.room = 0;
		ul.nicks = xmalloc((size_t)room * sizeof(ul.nicks[0]));
		ul.flags = xmalloc(room);
		if (ul.nicks == NULL || ul.flags == NULL) {
			if (ul.nicks)
				xfree(&ul.nicks);
			if (ul.flags)
				xfree(&ul.flags);
			return;
		}
		ul.room = room;
	}
	nick = &ch->nicks[ch->first_nick];
	while (nick && ul.count < ul.room) {
		strlcpy(ul.nicks[ul.count], nick->nick, sizeof(ul.nicks[0]));
		ul.flags[ul.count] = nick->flags;
		if (sel[0] && strcmp(sel, nick->nick) == 0)
			ul.selected = ul.count;
		/* (a half-op can kick and set most modes too) */
		if (ch->connection && (irc_nick_is_op(ch->connection,
		    nick->flags) || irc_nick_is_halfop(ch->connection,
		    nick->flags)) &&
		    strcasecmp(nick->nick, ch->connection->nick) == 0)
			ul.am_op = true;
		ul.count++;
		if (nick->next_nick == -1)
			break;
		nick = &ch->nicks[nick->next_nick];
	}
}

static void
ul_set_title(void)
{
	char t[96];
	Str255 pt;

	if (ul.channel)
		snprintf(t, sizeof(t), "%s: %d user%s", ul.channel->name,
		  ul.count, ul.count == 1 ? "" : "s");
	else
		snprintf(t, sizeof(t), "Users");
	pt[0] = strlen(t);
	memcpy(pt + 1, t, pt[0]);
	SetWTitle(ul.win, pt);
}

static void
ul_draw_rows(void)
{
	RGBColor black = { 0, 0, 0 }, red = { 0xDDDD, 0, 0 },
	    blue = { 0, 0, 0xCCCC }, orange = { 0xCCCC, 0x6666, 0 };
	struct irc_connection *conn = ul.channel ? ul.channel->connection :
	    NULL;
	Rect r;
	short i, row;
	char prefix;

	EraseRect(&ul.list_r);
	TextFont(geneva);
	TextSize(9);
	for (row = 0; row < ul_rows_visible(); row++) {
		i = ul.top + row;
		if (i >= ul.count)
			break;
		SetRect(&r, ul.list_r.left, ul.list_r.top + row * UL_ROW,
		  ul.list_r.right, ul.list_r.top + (row + 1) * UL_ROW);
		/* ops (and owners, admins) red, half-ops orange, voiced
		   blue, with the server's symbol for their rank */
		prefix = conn ? irc_nick_prefix(conn, ul.flags[i]) : '\0';
		RGBForeColor(conn && irc_nick_is_op(conn, ul.flags[i]) ? &red :
		  conn && irc_nick_is_halfop(conn, ul.flags[i]) ? &orange :
		  conn && irc_nick_is_voice(conn, ul.flags[i]) ? &blue :
		  &black);
		MoveTo(r.left + 4, r.bottom - 3);
		if (prefix)
			DrawChar(prefix);
		MoveTo(r.left + 12, r.bottom - 3);
		DrawText(ul.nicks[i], 0, strlen(ul.nicks[i]));
		RGBForeColor(&black);
		if (i == ul.selected)
			InvertRect(&r);
	}
	FrameRect(&ul.list_r);
}

static void
ul_draw_modes(void)
{
	short n;
	Rect r;
	bool on;

	TextFont(geneva);
	TextSize(9);
	for (n = 0; n < 8; n++) {
		r = ul.mode_r[n];
		on = ul.channel && strchr(ul.channel->mode, mode_chars[n]);
		EraseRect(&r);
		FrameRect(&r);
		if (on) {
			Rect in = r;
			InsetRect(&in, 1, 1);
			PaintRect(&in);
			TextMode(srcBic);
		}
		MoveTo(r.left + (r.right - r.left) / 2 - 2, r.bottom - 5);
		DrawChar(mode_chars[n]);
		TextMode(srcOr);
	}
}

static void
ul_refresh_controls(void)
{
	short n, max;
	bool have = ul.selected >= 0;

	for (n = 0; n < B_COUNT; n++)
		HiliteControl(ul.btn[n],
		  (have && (!btn_needs_op[n] || ul.am_op)) ? 0 : 255);
	max = ul.count - ul_rows_visible();
	if (max < 0)
		max = 0;
	SetControlMaximum(ul.sb, max);
	if (ul.top > max)
		ul.top = max;
	SetControlValue(ul.sb, ul.top);
}

static void
ul_redraw(void)
{
	GrafPtr old;

	GetPort(&old);
	SetPort(ul.win);
	ul_set_title();
	ul_refresh_controls();
	ul_draw_rows();
	ul_draw_modes();
	TextFont(systemFont);
	TextSize(12);
	SetPort(old);
}

static void
ul_update(struct focusable *f, EventRecord *e)
{
	(void)f;
	if (e->what == activateEvt)
		return;
	EraseRect(&ul.win->portRect);
	DrawControls(ul.win);
	ul_draw_rows();
	ul_draw_modes();
	ul_draw_grow();
	TextFont(systemFont);
	TextSize(12);
}

/* shows a balloon for the mode switch or button under the mouse, when
   Balloon Help is on */
static void
ul_balloons(void)
{
	Point g, p;
	WindowPtr w;
	short item = -1, n;
	Rect r;
	const char *text = NULL;
	HMMessageRecord msg;
	GrafPtr old;

	if (!HMGetBalloons())
		return;
	GetPort(&old);
	SetPort(ul.win);
	GetMouse(&p);           /* in the Users window's coordinates */
	g = p;
	LocalToGlobal(&g);
	if (FindWindow(g, &w) == inContent && w == ul.win) {
		for (n = 0; n < 8 && item < 0; n++)
			if (PtInRect(p, &ul.mode_r[n])) {
				item = n;
				text = mode_help[n];
				r = ul.mode_r[n];
			}
		for (n = 0; n < B_COUNT && item < 0; n++)
			if (PtInRect(p, &(*ul.btn[n])->contrlRect)) {
				item = 8 + n;
				text = btn_help[n];
				r = (*ul.btn[n])->contrlRect;
			}
	}
	if (item != ul.balloon) {
		if (ul.balloon >= 0)
			HMRemoveBalloon();
		ul.balloon = item;
		if (item >= 0) {
			Point tip;
			memset(&msg, 0, sizeof(msg));
			msg.hmmHelpType = khmmString;
			msg.u.hmmString[0] = strlen(text);
			memcpy(msg.u.hmmString + 1, text, msg.u.hmmString[0]);
			tip.h = r.left + (r.right - r.left) / 2;
			tip.v = r.top + (r.bottom - r.top) / 2;
			LocalToGlobal(&tip);
			LocalToGlobal((Point *)&r.top);
			LocalToGlobal((Point *)&r.bottom);
			HMShowBalloon(&msg, tip, &r, NULL, 0, 0, kHMRegularWindow);
		}
	}
	SetPort(old);
}

static void
ul_idle(struct focusable *f, EventRecord *e)
{
	struct irc_channel *ch = ul_target();

	ul_balloons();

	(void)f;
	(void)e;
	if (ch != ul.channel) {
		ul.channel = ch;
		ul.top = 0;
		ul.selected = -1;
		ul.dirty = true;
	}
	if (ul.dirty) {
		ul.dirty = false;
		ul_load();
		ul_redraw();
	}
}

/* the selected person's nick, or NULL */
const char *
userlist_selected_nick(void)
{
	if (ul.selected < 0 || ul.selected >= ul.count)
		return NULL;
	return ul.nicks[ul.selected];
}

/* runs a command as if typed in the channel's window */
static void
ul_command(const char *fmt, const char *nick)
{
	char line[200];
	struct irc_channel *ch = ul.channel;

	if (ch == NULL || ch->connection == NULL)
		return;
	snprintf(line, sizeof(line), fmt, nick, nick);
	irc_process_input(ch->connection, ch, NULL, line);
}

static void
ul_button(short b)
{
	char nick[32];
	char text[64];

	if (ul.selected < 0 || ul.selected >= ul.count)
		return;
	strlcpy(nick, ul.nicks[ul.selected], sizeof(nick));
	switch (b) {
	case B_OP:	ul_command("/op %s", nick); break;
	case B_DEOP:	ul_command("/deop %s", nick); break;
	case B_KICK:	ul_command("/kick %s", nick); break;
	case B_BAN:	ul_command("/ban %s", nick); break;
	case B_BANKICK:	ul_command("/kb %s", nick); break;
	case B_PING:	ul_command("/ping %s", nick); break;
	case B_WHOIS:	ul_command("/whois %s", nick); break;
	case B_QUERY:	ul_command("/query %s", nick); break;
	case B_MSG:
		/* start a private message in the Input Line */
		snprintf(text, sizeof(text), "/msg %s ", nick);
		inputline_set_text(text);
		break;
	}
}

static void
ul_mode_click(short n)
{
	char line[80];
	bool on;

	if (ul.channel == NULL)
		return;
	if (!ul.am_op) {
		SysBeep(10);
		return;
	}
	on = strchr(ul.channel->mode, mode_chars[n]) != NULL;
	if (!on && (mode_chars[n] == 'l' || mode_chars[n] == 'k')) {
		/* these need a value: start the command in the Input Line */
		snprintf(line, sizeof(line), "/mode %s +%c ", ul.channel->name,
		  mode_chars[n]);
		inputline_set_text(line);
		return;
	}
	snprintf(line, sizeof(line), "/mode %s %c%c", ul.channel->name,
	  on ? '-' : '+', mode_chars[n]);
	irc_process_input(ul.channel->connection, ul.channel, NULL, line);
}

static pascal void
ul_scroll_action(ControlHandle c, short part)
{
	short v = GetControlValue(c), page = ul_rows_visible() - 1;

	switch (part) {
	case kControlUpButtonPart:	v -= 1; break;
	case kControlDownButtonPart:	v += 1; break;
	case kControlPageUpPart:	v -= page; break;
	case kControlPageDownPart:	v += page; break;
	default:			return;
	}
	SetControlValue(c, v);
	ul.top = GetControlValue(c);
	ul_draw_rows();
}

static void
ul_mouse_down(struct focusable *f, EventRecord *e)
{
	Point p = e->where;
	ControlHandle c;
	short part, n, row;
	static ControlActionUPP action = NULL;

	(void)f;
	SetPort(ul.win);
	GlobalToLocal(&p);

	if (PtInRect(p, &ul.list_r)) {
		row = ul.top + (p.v - ul.list_r.top) / UL_ROW;
		if (row >= ul.count)
			row = -1;
		/* a double click opens a private chat */
		if (row >= 0 && row == ul.last_click_row &&
		    TickCount() - ul.last_click <= GetDblTime()) {
			ul.selected = row;
			ul_button(B_QUERY);
		}
		ul.selected = row;
		ul.last_click = TickCount();
		ul.last_click_row = row;
		ul_refresh_controls();
		ul_draw_rows();
		TextFont(systemFont);
		TextSize(12);
		return;
	}
	for (n = 0; n < 8; n++) {
		if (PtInRect(p, &ul.mode_r[n])) {
			ul_mode_click(n);
			return;
		}
	}
	part = FindControl(p, ul.win, &c);
	if (part == 0)
		return;
	if (c == ul.sb) {
		if (part == kControlIndicatorPart) {
			TrackControl(c, p, NULL);
			ul.top = GetControlValue(c);
			ul_draw_rows();
		} else {
			if (action == NULL)
				action = NewControlActionUPP(ul_scroll_action);
			TrackControl(c, p, action);
		}
		TextFont(systemFont);
		TextSize(12);
		return;
	}
	if (TrackControl(c, p, NULL)) {
		for (n = 0; n < B_COUNT; n++)
			if (c == ul.btn[n])
				ul_button(n);
	}
}

/* scrolls so the selected row shows */
static void
ul_show_selected(void)
{
	short rows = ul_rows_visible();

	if (ul.selected < 0)
		return;
	if (ul.selected < ul.top)
		ul.top = ul.selected;
	else if (ul.selected >= ul.top + rows)
		ul.top = ul.selected - rows + 1;
}

static void
ul_select(short row)
{
	GrafPtr old;

	if (row < 0 || row >= ul.count)
		return;
	ul.selected = row;
	ul_show_selected();
	GetPort(&old);
	SetPort(ul.win);
	ul_refresh_controls();
	ul_draw_rows();
	TextFont(systemFont);
	TextSize(12);
	SetPort(old);
}

/* in the Users window: letters find a nick (typed within a second of each
   other they add up: "ZZ" then "d" finds ZZdawg), up and down arrows move
   the selection; other keys go to the Input Line */
static void
ul_key(struct focusable *f, EventRecord *e)
{
	char k = e->message & charCodeMask;
	size_t len;
	short i;

	if (e->modifiers & cmdKey) {
		inputline_key(f, e);
		return;
	}
	if (k == 0x1E || k == 0x1F) {		/* up, down */
		if (ul.count == 0)
			return;
		if (ul.selected < 0)
			ul_select(k == 0x1E ? ul.count - 1 : 0);
		else
			ul_select(ul.selected + (k == 0x1E ? -1 : 1));
		return;
	}
	if ((unsigned char)k > ' ' && k != 0x7F) {
		if (TickCount() - ul.find_at > 60)
			ul.find[0] = '\0';
		ul.find_at = TickCount();
		len = strlen(ul.find);
		if (len < sizeof(ul.find) - 1) {
			ul.find[len] = k;
			ul.find[len + 1] = '\0';
		}
		len = strlen(ul.find);
		for (i = 0; i < ul.count; i++)
			if (strncasecmp(ul.nicks[i], ul.find, len) == 0) {
				ul_select(i);
				return;
			}
		/* no nick starts that way: the nearest after it, alphabetically
		   (the list is in groups, ops first, so look through them all) */
		{
			short best = -1;
			for (i = 0; i < ul.count; i++)
				if (strncasecmp(ul.nicks[i], ul.find, len) > 0 &&
				  (best < 0 || strcasecmp(ul.nicks[i],
				  ul.nicks[best]) < 0))
					best = i;
			if (best >= 0)
				ul_select(best);
		}
		return;
	}
	inputline_key(f, e);
}

static bool
ul_quit(struct focusable *f)
{
	(void)f;
	winpos_remember("users", ul.win);
	return true;
}
