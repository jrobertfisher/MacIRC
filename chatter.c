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

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include "chatter.h"
#include "irc.h"
#include "settings.h"
#include "inputline.h"
#include "userlist.h"
#include "winpos.h"
#include "util.h"
#include "debuglog.h"
#include "utf8.h"

#define NICK_LIST_WIDTH			75
#define CHATTER_SCRAP_ELEMENTS	64
#define MAX_TAB_WIDTH			120
#define TAB_BAR_HEIGHT			15

static Handle scrp_rec_h = NULL;
static Pattern tab_bar_pattern;
static Rect zerorect = { 0, 0, 0, 0 };
static BitMap shadow_cur_bits;

void chatter_layout(struct chatter *chatter, bool init, Rect *init_bounds);
void chatter_update_titlebar(struct chatter *chatter);
static void chatter_dispose_window(struct chatter *chatter, bool from_close);

/* MacIRC: the remembered-position key for the next child window */
static char chatter_next_key[64];

/* MacIRC: a window's remembered-position key: "console" for the server
   window, else its channel or person */
void
chatter_winpos_key(struct chatter *chatter, char *out, size_t len)
{
	/* set when the window is made: by the time a channel window closes
	   (quitting), its channel may already be gone */
	strlcpy(out, chatter->pos_key[0] ? chatter->pos_key : "console", len);
}
void chatter_draw_tab_bar(struct chatter *chatter);
void chatter_layout_tab(struct chatter *chatter, struct chatter_tab *tab,
  Rect *win_bounds, bool init);
void chatter_focus_tab(struct chatter *chatter, struct chatter_tab *tab);
void chatter_draw_grow_icon(struct chatter *chatter);
void chatter_autoscroll(struct chatter *chatter, TEHandle te,
  ControlHandle scroller, bool force);
void chatter_set_input(struct chatter *chatter, char *input, size_t len);
short chatter_wait_type(struct focusable *focusable);
void chatter_mouse_down(struct focusable *focusable, EventRecord *event);
void chatter_resize(struct focusable *focusable, EventRecord *event);
bool chatter_menu(struct focusable *focusable, short menu, short item);
void chatter_update_menu(struct focusable *focusable);
void chatter_idle(struct focusable *focusable, EventRecord *event);
void chatter_update(struct focusable *focusable, EventRecord *event);
void chatter_resume(struct focusable *focusable, EventRecord *event);
bool chatter_close(struct focusable *focusable);
bool chatter_quit(struct focusable *focusable);
void chatter_use_shadow(struct chatter *chatter);
void chatter_reveal_shadow(struct chatter *chatter);
bool chatter_tab_complete(struct chatter *chatter);

struct chatters_head chatters_list = SLIST_HEAD_INITIALIZER(chatters_list);

/* MacIRC: is there Color QuickDraw (an LC, a II, a PowerPC...)? */
static bool
has_color_qd(void)
{
	long qd;

	return Gestalt(gestaltQuickdrawVersion, &qd) == noErr &&
	  qd >= gestalt8BitQD;
}

/* MacIRC: a new chat window. A console (child false) starts with the
   connection's tab; a channel or private chat window (child true) starts
   empty, and chatter_add_tab puts its one tab in it. */
static struct chatter *
chatter_new_window(bool child)
{
	struct focusable *focusable;
	struct chatter *chatter;
	char title[64];
	Rect bounds = { 0 };
	short padding = 20, width, height;
	static short cascade = 0;

	GetIndPattern(&tab_bar_pattern, sysPatListID, 23);
	
	chatter = xmalloczero(sizeof(struct chatter));
	if (chatter == NULL)
		return NULL;
	SLIST_INIT(&chatter->tabs_list);
	chatter->child = child;

	focusable = xmalloczero(sizeof(struct focusable));
	if (focusable == NULL) {
		xfree(&chatter);
		return NULL;
	}
	chatter->focusable = focusable;
	
	width = screenBits.bounds.right - screenBits.bounds.left - padding;
	width = MIN(width, 640);
	height = screenBits.bounds.bottom - screenBits.bounds.top -
	  padding - (GetMBarHeight() * 2);
	height = MIN(height, 350);
	center_in_screen(width, height, true, &bounds);
	if (child) {
		/* each new channel window a little down and right of the last */
		cascade = (cascade + 1) % 6;
		OffsetRect(&bounds, cascade * 20 - 40, cascade * 20 - 40);
		if (bounds.top < GetMBarHeight() + 20)
			OffsetRect(&bounds, 0, GetMBarHeight() + 20 - bounds.top);
		if (bounds.left < 4)
			OffsetRect(&bounds, 4 - bounds.left, 0);
	}

	/* MacIRC: a color window where there's Color QuickDraw (for the
	   text colors); it draws straight to the screen, as the off-screen
	   copy below is black and white */
	chatter->color = has_color_qd();

	width = screenBits.bounds.right - screenBits.bounds.left;
	height = screenBits.bounds.bottom - screenBits.bounds.top;
	chatter->shadow.rowBytes = (((width - 1) / 16) + 1) * 2;
	if (!chatter->color)
		chatter->shadow.baseAddr =
		  xmalloczero((long)chatter->shadow.rowBytes * height);
	if (!chatter->color && chatter->shadow.baseAddr == NULL) {
		xfree(&chatter);
		xfree(&focusable);
		warn("malloc(%ld) failed",
		  (long)(chatter->shadow.rowBytes * height));
		return NULL;
	}
	
	/* MacIRC: where this window was last time (the server window, or a
	   channel's or person's window by name) */
	strlcpy(chatter->pos_key, child ? chatter_next_key : "console",
	  sizeof(chatter->pos_key));
	chatter_next_key[0] = '\0';
	winpos_get(chatter->pos_key, &bounds);

	snprintf(title, sizeof(title), "%s: Disconnected", PROGRAM_NAME);
	dlog("chatter_init: before NewWindow");
	if (chatter->color)
		chatter->win = NewCWindow(0L, &bounds, CtoPstr(title), false,
		  documentProc, (WindowPtr)-1L, true, 0);
	else
		chatter->win = NewWindow(0L, &bounds, CtoPstr(title), false,
		  documentProc, (WindowPtr)-1L, true, 0);
	if (!chatter->win)
		panic("Can't create chatter window");
	
	dlog("chatter_init: window made");
	SetPort(chatter->win);
	TextFont(applFont);
	TextSize(CHATTER_FONT_SIZE);

	bounds.right -= bounds.left;
	bounds.bottom -= bounds.top;
	bounds.top = bounds.left = 0;
	chatter_layout(chatter, true, &bounds);

	dlog("chatter_init: layout done");
	focusable->win = chatter->win;
	focusable->cookie = chatter;
	focusable->wait_type = chatter_wait_type;
	focusable->idle = chatter_idle;
	focusable->key_down = inputline_key;	/* MacIRC: typing goes to the Input Line */
	focusable->mouse_down = chatter_mouse_down;
	focusable->update = chatter_update;
	focusable->close = chatter_close;
	focusable->quit = chatter_quit;
	focusable->resize = chatter_resize;
	focusable->menu = chatter_menu;
	focusable->update_menu = chatter_update_menu;
	focusable->resume = chatter_resume;
	focusable_add(focusable);
	
	dlog("chatter_init: focusable added");
	chatter_update_menu(focusable);
	chatter_draw_tab_bar(chatter);
	
	strlcpy(chatter->menu_title, "Disconnected", sizeof(chatter->menu_title));
	  
	SLIST_APPEND(&chatters_list, chatter, chatter, list);
	chatter_rebuild_window_menu();
	return chatter;
}

struct chatter *
chatter_init(const char *server, const unsigned short port,
  const char *password, const char *nick, const char *ident,
  const char *realname, bool hide_motd, const char *channel, bool tls)
{
	struct chatter *chatter, *w;
	struct chatter_tab *tab;
	Rect bounds;

	/* MacIRC: one server window; another connection gets a tab in it */
	SLIST_FOREACH(w, &chatters_list, list) {
		if (!w->child && !w->closing) {
			SetPort(w->win);
			tab = chatter_add_tab(w, NULL, NULL, NULL, NULL);
			if (tab == NULL)
				return NULL;
			tab->conn = irc_connect(w, server, port, password, nick,
			  ident, realname, hide_motd, channel, tls);
			focusable_show(w->focusable);
			chatter_update_titlebar(w);
			chatter_draw_tab_bar(w);
			return w;
		}
	}

	chatter = chatter_new_window(false);
	if (chatter == NULL)
		return NULL;
	bounds = chatter->win->portRect;

	dlog("chatter_init: window menu done");
	chatter_printf(chatter, NULL, NULL,
	  "$B***$0 Welcome to %s %s",
	  PROGRAM_NAME, get_version(false));

	dlog("chatter_init: welcome printed");
	tab = SLIST_FIRST(&chatter->tabs_list);
	tab->conn = irc_connect(chatter, server, port, password, nick, ident,
	  realname, hide_motd, channel, tls);
	
	DrawControls(chatter->win);
	chatter_update_titlebar(chatter);
	chatter_draw_tab_bar(chatter);
	
	ValidRect(&bounds);

	return chatter;
}

short
chatter_wait_type(struct focusable *focusable)
{
	struct irc_connection *conn;
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	short n;
	
	SLIST_FOREACH(conn, &irc_connections_list, list) {
		/* MacIRC: keep the TLS handshake moving */
		if (conn->ibuflen || (conn->state == IRC_STATE_TLS_HANDSHAKE &&
		  !conn->tls_waiting))
			return WAIT_TYPE_URGENT;
		/* MacIRC: lines waiting their turn to be sent */
		if (conn->sendq_count)
			return WAIT_TYPE_FOREGROUND;
		/* MacIRC: looking up the server or connecting to it */
		if (conn->state == IRC_STATE_RESOLVING ||
		  conn->state == IRC_STATE_CONNECTING)
			return WAIT_TYPE_FOREGROUND;
	}
	
	if (!focusable->visible)
		return WAIT_TYPE_BACKGROUND;

	return WAIT_TYPE_FOREGROUND;
}

void
chatter_layout(struct chatter *chatter, bool init, Rect *win_bounds)
{
	Rect bounds, inset_bounds;
	Rect control_bounds = { 0 };
	struct chatter_tab *tab;
	
	if (win_bounds == NULL)
		win_bounds = &chatter->win->portRect;

	/* input: MacIRC keeps the field (Return and Tab completion work on it)
	   but gives it no room; the Input Line window is where you type */
	bounds.left = win_bounds->left + 3;
	bounds.right = win_bounds->right - SCROLLBAR_WIDTH + 1 - 3;
	bounds.top = win_bounds->bottom;
	bounds.bottom = win_bounds->bottom;
	inset_bounds = bounds;
	inset_bounds.top += 1;
	inset_bounds.bottom -= 1;
	inset_bounds.right = win_bounds->right * 2;
	if (init) {
		dlog("layout: TENew");
		chatter->input_te = TENew(&inset_bounds, &bounds);
		dlog("layout: TENew done %lx", (long)chatter->input_te);
		HLock(chatter->input_te);
		(*(chatter->input_te))->crOnly = -1;
		HUnlock(chatter->input_te);
		TEAutoView(true, chatter->input_te);
		dlog("layout: TEActivate input");
		TEActivate(chatter->input_te);
		dlog("layout: input ready");
	} else {
		HLock(chatter->input_te);
		(*(chatter->input_te))->viewRect = bounds;
		(*(chatter->input_te))->destRect = inset_bounds;
		TECalText(chatter->input_te);
		HUnlock(chatter->input_te);
	}

	if (init) {
		if (!chatter->child)
			chatter_add_tab(chatter, win_bounds, NULL, NULL, NULL);
	} else {
		SLIST_FOREACH(tab, &chatter->tabs_list, list) {
			chatter_layout_tab(chatter, tab, win_bounds, false);
		}
	}
}

struct chatter_tab *
chatter_add_tab(struct chatter *chatter, Rect *win_bounds,
  struct irc_connection *conn, struct irc_channel *channel,
  char *query_nick)
{
	struct chatter_tab *tab = NULL;
	Rect bounds, inset_bounds;
	Rect data_bounds = { 0, 0, 0, 1 }; /* tlbr */
	Point cell_size = { 0 };
	Cell cell = { 0, 0 };
	
	if (channel && query_nick)
		panic("chatter_add_tab called for both channel and query");

	/* MacIRC: in windows mode (the default), a channel or private chat
	   gets a window of its own; if it has one already, bring it forward */
	if (conn && !settings.use_tabs && (channel || query_nick) &&
	  !chatter->child) {
		struct chatter *w;
		tab = chatter_find_tab(chatter, conn,
		  channel ? channel->name : query_nick);
		if (tab) {
			focusable_show(tab->chatter->focusable);
			SelectWindow(tab->chatter->win);
			return tab;
		}
		strlcpy(chatter_next_key, channel ? channel->name : query_nick,
		  sizeof(chatter_next_key));
		w = chatter_new_window(true);
		if (w == NULL)
			return NULL;
		tab = chatter_add_tab(w, NULL, conn, channel, query_nick);
		chatter_update_titlebar(w);
		chatter_draw_tab_bar(w);
		focusable_show(w->focusable);
		SelectWindow(w->win);
		return tab;
	}

	if (conn)
		chatter_use_shadow(chatter);

	if (conn && (tab = chatter_find_tab(chatter, conn,
	  channel ? channel->name : query_nick))) {
		chatter_focus_tab(tab->chatter, tab);
		chatter_reveal_shadow(chatter);
		return tab;
	}

	if (win_bounds == NULL)
		win_bounds = &chatter->win->portRect;

	tab = xmalloczero(sizeof(struct chatter_tab));
	if (tab == NULL)
		panic("Out of memory for new tab");
	SLIST_APPEND(&chatter->tabs_list, tab, chatter_tab, list);
	chatter->ntabs++;
	tab->chatter = chatter;
	tab->conn = conn;
	tab->channel = channel;
	if (query_nick)
		strlcpy(tab->query_nick, query_nick, sizeof(tab->query_nick));

	chatter_layout_tab(chatter, tab, win_bounds, true);
	dlog("add_tab: focus");
	chatter_focus_tab(chatter, tab);
	dlog("add_tab: focused");

	if (conn)
		chatter_reveal_shadow(chatter);

	return tab;
}

void
chatter_layout_tab(struct chatter *chatter, struct chatter_tab *tab,
  Rect *win_bounds, bool init)
{
	Rect bounds, inset_bounds;
	Rect data_bounds = { 0, 0, 0, 1 }; /* tlbr */
	Point cell_size = { 0 };
	Cell cell = { 0, 0 };
	
	if (win_bounds == NULL)
		win_bounds = &chatter->win->portRect;

	bounds.bottom = (*(chatter->input_te))->viewRect.top - 15;

	/* MacIRC: no nick list in the window; the Users window shows the
	   front channel's users (tab->nick_list stays NULL) */

	/* messages scrollbar */
	bounds.top = -1;
	bounds.right = win_bounds->right + 1;
	bounds.left = bounds.right - SCROLLBAR_WIDTH;
	bounds.bottom += 1;
	if (init) {
		dlog("layout_tab: NewControl");
		tab->messages_scroller = NewControl(chatter->win, &bounds,
		  "\p", true, 1, 1, 1, scrollBarProc, 0L);
	} else {
		HLock(tab->messages_scroller);
		MoveControl(tab->messages_scroller, bounds.left, bounds.top);
		SizeControl(tab->messages_scroller, bounds.right - bounds.left,
		  bounds.bottom - bounds.top);
	}
	
	/* messages */
	bounds.right = (*(tab->messages_scroller))->contrlRect.left;
	bounds.left = 0;
	bounds.top = 0;
	bounds.bottom -= 1;
	inset_bounds = bounds;
	InsetRect(&inset_bounds, 4, 4);
	EraseRect(&bounds);
	if (init) {
		dlog("layout_tab: TEStylNew");
		tab->messages_te = TEStylNew(&inset_bounds, &bounds);
		dlog("layout_tab: TEStylNew done");
		/* MacIRC: no custom caret hook for now. Wallops installed one to
		   hide the caret in the message area, but its calling convention
		   isn't certain and a mismatch corrupts TextEdit's stack. At worst
		   a caret shows at the end of the messages. */
		dlog("layout_tab: TEActivate messages");
		TEActivate(tab->messages_te);
		dlog("layout_tab: autoscroll");
		chatter_autoscroll(chatter, tab->messages_te,
		  tab->messages_scroller, false);
	} else {
		HLock(tab->messages_te);
		(*(tab->messages_te))->viewRect = bounds;
		(*(tab->messages_te))->destRect = inset_bounds;
		TECalText(tab->messages_te);
	}
	
	HUnlock(tab->messages_te);
	HUnlock(tab->messages_scroller);
}

void
chatter_set_input(struct chatter *chatter, char *input, size_t len)
{
	TESetText(input, len, chatter->input_te);
	TEPinScroll(-SHRT_MAX, SHRT_MAX, chatter->input_te);
	TEIdle(chatter->input_te);
	/* this is needed to get TEIdle working again */
	TESelView(chatter->input_te);
}

void
chatter_focus_tab(struct chatter *chatter, struct chatter_tab *tab)
{
	RgnHandle clip;
	Rect r;

	if (chatter->current_tab && chatter->current_tab == tab)
		return;
	
	chatter_use_shadow(chatter);
	
	if (chatter->current_tab) {
		/*
		 * Doing the HideControl takes out the top line of our tab bar,
		 * so clip to just above it
		 */
		HLock(chatter->current_tab->messages_scroller);
		GetClip(clip = NewRgn());
		r.left = 0;
		r.top = 0;
		r.bottom = (*(chatter->current_tab->messages_scroller))->contrlRect.bottom
		   - 1;
		if (chatter->current_tab->nick_list)
			r.right = (*(chatter->current_tab->nick_list))->rView.right;
		else
			r.right = (*(chatter->current_tab->messages_scroller))->contrlRect.right;
		ClipRect(&r);
		HUnlock(chatter->current_tab->messages_scroller);
		
		EraseRect(&r);
		TEDeactivate(chatter->current_tab->messages_te);
		if (chatter->current_tab->nick_list) {
			LActivate(false, chatter->current_tab->nick_list);
			LDoDraw(false, chatter->current_tab->nick_list);
		}
		
		/* HideControl will flash, clip it out */
		r.right = 0;
		ClipRect(&r);
		HideControl(chatter->current_tab->messages_scroller);
		
		SetClip(clip);
		DisposeRgn(clip);
	}
	
	chatter->current_tab = tab;
	dlog("focus: erase");
	HLock(tab->messages_te);
	EraseRect(&(*(tab->messages_te))->viewRect);
	dlog("focus: TEActivate");
	TEActivate(tab->messages_te);
	dlog("focus: TEUpdate");
	TEUpdate(&(*(tab->messages_te))->viewRect, tab->messages_te);
	HUnlock(tab->messages_te);
	dlog("focus: ShowControl");
	ShowControl(tab->messages_scroller);
	dlog("focus: shown");
	if (tab->nick_list) {
		HLock(tab->nick_list);
		EraseRect(&(*(tab->nick_list))->rView);
		LDoDraw(true, tab->nick_list);
		LActivate(true, tab->nick_list);
		LUpdate(chatter->win->visRgn, tab->nick_list);
		HUnlock(tab->nick_list);
	}
	
	dlog("focus: input");
	HLock(chatter->input_te);
	EraseRect(&(*(chatter->input_te))->viewRect);
	TEUpdate(&(*(chatter->input_te))->viewRect, chatter->input_te);
	HUnlock(chatter->input_te);
	dlog("focus: DrawControls");
	DrawControls(chatter->win);
	dlog("focus: tab bar");
	chatter_draw_tab_bar(chatter);
	dlog("focus: reveal");
	chatter_reveal_shadow(chatter);
	/* MacIRC: the tab's server in the title; only once drawing is back
	   on screen (the Window Manager places the title by the port) */
	if (chatter->shadow_refcnt == 0)
		chatter_update_titlebar(chatter);
	dlog("focus: menu");
	if (chatter->focusable)
		chatter_update_menu(chatter->focusable);
	
	/* invalidate any current tab completion */
	chatter->tab_comp_match[0] = chatter->tab_comp_input[0] = '\0';
}

void
chatter_resume(struct focusable *focusable, EventRecord *event)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);

	/* MacIRC: the windows keep their order, and only the front one is
	   active (each window brought itself forward here, so the last one
	   ended up in front) */
	if (chatter->win == FrontWindow()) {
		if (chatter->current_tab->nick_list)
			LActivate(true, chatter->current_tab->nick_list);
		TEActivate(chatter->current_tab->messages_te);
		TEActivate(chatter->input_te);
	}
	SetPort(chatter->win);
	InvalRect(&chatter->win->portRect);
}

bool
chatter_close(struct focusable *focusable)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab;
	struct irc_connection *conn, *tconn;
	bool connected = false;

	if (chatter->child) {
		/* MacIRC: closing a channel window leaves the channel; closing a
		   private chat window just closes it */
		chatter->closing = true;
		tab = SLIST_FIRST(&chatter->tabs_list);
		if (tab)
			chatter_close_tab(chatter, tab);
		chatter_dispose_window(chatter, true);
		return true;
	}
	
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		if (tab->conn && tab->conn->state == IRC_STATE_CONNECTED) {
			connected = true;
			break;
		}
	}
	
	if (connected && !chatter->quitting) {
		focusable_hide(focusable);
		return false;
	}

	/* MacIRC: this connection's private chat windows close with it (its
	   channel windows close as its channels are freed, below) */
	{
		struct chatter *w, *tw;
		SLIST_FOREACH_SAFE(w, &chatters_list, list, tw) {
			if (!w->child || w == chatter)
				continue;
			tab = SLIST_FIRST(&w->tabs_list);
			if (tab && tab->conn && tab->conn->chatter == chatter &&
			  tab->channel == NULL)
				chatter_dispose_window(w, false);
		}
	}

	SLIST_FOREACH_SAFE(conn, &irc_connections_list, list, tconn) {
		if (conn->chatter == chatter) {
			irc_close_connection(conn);
			/* this will kill any channels as well */
			irc_dealloc_connection(conn);
		}
	}
	
	if (chatter->shadow.baseAddr)
		xfree(&chatter->shadow.baseAddr);
	
	winpos_remember(chatter->pos_key, chatter->win);
	SLIST_REMOVE(&chatters_list, chatter, chatter, list);
	chatter_rebuild_window_menu();
	DisposeWindow(focusable->win);
	
	return true;
}

/* MacIRC: closes a channel or private chat window: its tab (if any is
   left), its menu item, its parts, the window. from_close: called from its
   close box, where focusable_close takes it out of the list afterwards. */
static void
chatter_dispose_window(struct chatter *chatter, bool from_close)
{
	struct focusable *focusable = chatter->focusable;
	struct chatter_tab *tab;
	char key[64];

	chatter_winpos_key(chatter, key, sizeof(key));
	winpos_remember(key, chatter->win);

	while ((tab = SLIST_FIRST(&chatter->tabs_list)) != NULL) {
		if (tab->nick_list)
			LDispose(tab->nick_list);
		TEDispose(tab->messages_te);
		SLIST_REMOVE(&chatter->tabs_list, tab, chatter_tab, list);
		xfree(&tab);
	}
	SLIST_REMOVE(&chatters_list, chatter, chatter, list);
	chatter_rebuild_window_menu();
	if (chatter->input_te)
		TEDispose(chatter->input_te);
	if (chatter->shadow.baseAddr)
		xfree(&chatter->shadow.baseAddr);
	DisposeWindow(chatter->win);
	xfree(&chatter);
	if (!from_close) {
		focusable_remove(focusable);
		xfree(&focusable);
	}
}

bool
chatter_quit(struct focusable *focusable)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	
	chatter->quitting = true;
	focusable_close(focusable);
	
	return true;
}

void
chatter_update_titlebar(struct chatter *chatter)
{
	Str255 curtitle;
	char title[64], menu_title[64];
	struct chatter_tab *tab = chatter->current_tab;
	
	if (tab == NULL)
		return;
	if (chatter->child && tab->conn) {
		/* MacIRC: "#channel: server", "nick: server" */
		snprintf(title, sizeof(title), "%s: %s",
		  tab->channel ? tab->channel->name : tab->query_nick,
		  tab->conn->hostname);
		strlcpy(menu_title, title, sizeof(menu_title));
	} else if (!tab->conn || tab->conn->state <= IRC_STATE_DISCONNECTED) {
		snprintf(title, sizeof(title), "%s: Disconnected", PROGRAM_NAME);
		strlcpy(menu_title, "Disconnected", sizeof(menu_title));
	} else {
		snprintf(title, sizeof(title), "%s: %s@%s", PROGRAM_NAME,
		  tab->conn->nick, tab->conn->hostname);
		snprintf(menu_title, sizeof(menu_title),
		  "%s@%s", tab->conn->nick, tab->conn->hostname);
	}
	
	GetWTitle(chatter->win, &curtitle);
	PtoCstr(curtitle);
	
	if (strcmp((char *)&curtitle, title) != 0)
		SetWTitle(chatter->win, CtoPstr(title));

	if (strcmp(chatter->menu_title, menu_title) != 0) {
		strlcpy(chatter->menu_title, menu_title,
		  sizeof(chatter->menu_title));
		chatter_rebuild_window_menu();
	}
}

/* MacIRC: the Window menu lists every chat window, in the order they were
   opened, after "Hide Windows" and a line. Rebuilt whenever one opens,
   closes or changes title, so items and windows can't get out of step. */
void
chatter_rebuild_window_menu(void)
{
	struct chatter *w;
	short n;
	Str255 t;

	for (n = CountMItems(window_menu); n >= WINDOW_MENU_N_ID; n--)
		DelMenuItem(window_menu, n);
	n = WINDOW_MENU_N_ID;
	SLIST_FOREACH(w, &chatters_list, list) {
		/* append a placeholder, then set the real text, so characters
		   like ( ; / ! in titles aren't read as menu commands */
		AppendMenu(window_menu, "\px");
		t[0] = strlen(w->menu_title);
		memcpy(t + 1, w->menu_title, t[0]);
		SetMenuItemText(window_menu, n++, t);
	}
}

/* MacIRC: the chat window for Window menu item `item` */
struct chatter *
chatter_for_window_item(short item)
{
	struct chatter *w;
	short n = WINDOW_MENU_N_ID;

	SLIST_FOREACH(w, &chatters_list, list) {
		if (n++ == item)
			return w;
	}
	return NULL;
}

void
chatter_idle(struct focusable *focusable, EventRecord *event)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab;
	short n, was_state;
	bool redraw = false;
	
	TEIdle(chatter->input_te);
	
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		if (!tab->conn)
			continue;
		
		was_state = tab->conn->state;
		
		/* MacIRC: the connection is polled from its console only */
		if (!chatter->child)
			irc_process(tab->conn);
		
		if (tab->conn->state != was_state)
			redraw = true;
	}
	
	if (chatter->need_tab_bar_redraw) {
		redraw = true;
		chatter->need_tab_bar_redraw = false;
	}
	
	if (redraw) {
		/* MacIRC: in this window, whichever window was last drawn in */
		GrafPtr old_port;
		GetPort(&old_port);
		SetPort(chatter->win);
		chatter_draw_tab_bar(chatter);
		chatter_update_titlebar(chatter);
		SetPort(old_port);
	}
	
	if (chatter->shadow_refcnt != 0) {
		warn("shadow refcnt %d", chatter->shadow_refcnt);
		chatter_reveal_shadow(chatter);
		chatter->shadow_refcnt = 0;
	}
}

void
chatter_update(struct focusable *focusable, EventRecord *event)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab = chatter->current_tab;
	Rect r;
	short what = -1;
	
	if (event != NULL)
		what = event->what;
		
	switch (what) {
	case -1:
	case updateEvt:
		chatter_use_shadow(chatter);

		TextFont(applFont);
		TextSize(10);

		EraseRect(&chatter->win->portRect);

		if (tab->nick_list) {
			HLock(tab->nick_list);
			r = (*(tab->nick_list))->rView;
			HUnlock(tab->nick_list);
			LUpdate(chatter->win->visRgn, tab->nick_list);
			InsetRect(&r, -1, -1);
			FrameRect(&r);
		}
		
		HLock(tab->messages_te);
		r = (*(tab->messages_te))->viewRect;
		InsetRect(&r, -1, -1);
		FrameRect(&r);
		TEUpdate(&(*(tab->messages_te))->viewRect, tab->messages_te);
		HUnlock(tab->messages_te);
		
		HLock(chatter->input_te);
		r = (*(chatter->input_te))->viewRect;
		InsetRect(&r, -4, -1);
		FrameRect(&r);
		TEUpdate(&(*(chatter->input_te))->viewRect, chatter->input_te);
		HUnlock(chatter->input_te);
		
		DrawControls(chatter->win);
		
		chatter_draw_tab_bar(chatter);
		chatter_reveal_shadow(chatter);
		break;
	case activateEvt:
		if (event->modifiers & activeFlag) {
			if (tab->nick_list)
				LActivate(true, tab->nick_list);
			TEActivate(tab->messages_te);
			TEActivate(chatter->input_te);
		} else {
			if (tab->nick_list)
				LActivate(false, tab->nick_list);
			TEDeactivate(tab->messages_te);
			TEDeactivate(chatter->input_te);
		}
		break;
	}
}

void
chatter_draw_tab_bar(struct chatter *chatter)
{
	static char label[64];
	char *tlabel;
	Rect r, r2;
	RgnHandle clip;
	BitMap cur_bits;
	short tab_width, tab_offset, n, width;
	size_t len;
	static const char no_connection[] = "Disconnected";
	static const char connecting[] = "Connecting...";	/* MacIRC */
	struct chatter_tab *tab;

	TextFont(geneva);
	TextSize(9);
	
	tab_offset = 5;
	tab_width = (chatter->win->portRect.right -
	  chatter->win->portRect.left - tab_offset - tab_offset) /
	  (chatter->ntabs > 0 ? chatter->ntabs : 1);
	if (tab_width > MAX_TAB_WIDTH)
		tab_width = MAX_TAB_WIDTH;

	HLock(chatter->input_te);
	r.left = 0;
	r.right = chatter->win->portRect.right - chatter->win->portRect.left;
	r.bottom = (*(chatter->input_te))->viewRect.top;
	r.top = r.bottom - TAB_BAR_HEIGHT;
	HUnlock(chatter->input_te);

	if (chatter->child) {
		/* MacIRC: a channel window shows its topic here (a private chat
		   window, who it's with) instead of tabs */
		char topic[420];
		struct chatter_tab *t = SLIST_FIRST(&chatter->tabs_list);
		short tlen;

		if (t && t->channel)
			snprintf(topic, sizeof(topic), "Topic: %s",
			  t->channel->topic[0] ? t->channel->topic : "(none)");
		else if (t)
			snprintf(topic, sizeof(topic), "Private chat with %s",
			  t->query_nick);
		else
			topic[0] = '\0';
		r.left--;
		r.right++;
		EraseRect(&r);
		FrameRect(&r);
		r.left++;
		r.right--;
		GetClip(clip = NewRgn());
		r2 = r;
		InsetRect(&r2, 4, 1);
		ClipRect(&r2);
		tlen = strlen(topic);
		MoveTo(r2.left, r2.bottom - 3);
		DrawText(topic, 0, tlen);
		SetClip(clip);
		DisposeRgn(clip);
		TextFont(applFont);
		TextSize(CHATTER_FONT_SIZE);
		return;
	}

	FillRect(&r, &tab_bar_pattern);
	
	r.left--;
	r.right++;
	FrameRect(&r);
	r.left++;
	r.right--;

	r.left = tab_offset;
	r.bottom -= 2;
	r.right = r.left + tab_width;
	
	r2.left = r.left + 1;
	r2.right = r.right - 1;
	r2.top = r.top;
	r2.bottom = r2.top + 1;
	
	GetClip(clip = NewRgn());
	
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		tab->label_rect = r;
		
		EraseRect(&r);
		FrameRect(&r);
		if (tab == chatter->current_tab) {
			FrameRect(&r2);
			EraseRect(&r2);
			tab->have_activity = false;
		}

		ClipRect(&r);

		tlabel = label;
		if (tab->channel && tab->channel->mode[0])
			len = snprintf(label, sizeof(label), "%s (%s)",
			  tab->channel->name, tab->channel->mode);
		else if (tab->channel)
			len = strlcpy(label, tab->channel->name, sizeof(label));
		else if (tab->query_nick[0])
			len = strlcpy(label, tab->query_nick, sizeof(label));
		else if (tab->conn && tab->conn->state >= IRC_STATE_UNREGISTERED)
			len = strlcpy(label, tab->conn->hostname, sizeof(label));
		else if (tab->conn && tab->conn->state > IRC_STATE_DEAD) {
			tlabel = (char *)&connecting;
			len = sizeof(connecting) - 1;
		} else {
			tlabel = (char *)&no_connection;
			len = sizeof(no_connection) - 1;
		}
		
		if (tab->have_activity)
			TextFace(bold | condense);
		else
			TextFace(0);
		width = TextWidth(tlabel, 0, len);
		if (width > tab_width - 4)
			width = tab_width - 4;
		MoveTo(r.left + ((tab_width - width) / 2), r.bottom - 3);
		DrawText(tlabel, 0, len);

		SetClip(clip);
		
		r.left += tab_width + 2;
		r.right += tab_width + 2;
		r2.left += tab_width + 2;
		r2.right += tab_width + 2;
	}
	
	DisposeRgn(clip);
	
	TextFont(applFont);
	TextSize(10);
	TextFace(0);

	chatter_draw_grow_icon(chatter);
}

void
chatter_draw_grow_icon(struct chatter *chatter)
{
	Rect r, *te;
	RgnHandle tmp;
	WindowPtr win = chatter->win;
	
	/*
	 * Our input bar is taller than a scrollbar, so we can't use the
	 * normal DrawGrowIcon or our DrawGrowIconOnly
	 */
	HLock(chatter->input_te);
	te = &(*(chatter->input_te))->viewRect;
	
	r = win->portRect;
	r.top = r.bottom - (te->bottom - te->top + 1);
	r.left = r.right - SCROLLBAR_WIDTH + 1;
	r.right += 1;
	r.bottom += 1;
	FrameRect(&r);

	r.bottom -= 2;
	r.right -= 2;
	r.top = r.bottom - 9;
	r.left = r.right - 9;
	FrameRect(&r);
	
	r.top -= 3;
	r.left -= 2;
	r.bottom -= 4;
	r.right -= 4;
	EraseRect(&r);
	FrameRect(&r);
	
	HUnlock(chatter->input_te);
}

/* MacIRC: is this a character that can be in a channel name? */
static bool
chan_char(unsigned char c)
{
	return c > ' ' && c != ',' && c != 0x07;
}

/* MacIRC: does this look like a channel to link to? # does; so does
   any other channel type the server has, except + & and !, which in
   text are more often something else ("+Ptn" modes, "& co") */
static bool
link_channel(struct irc_connection *conn, const char *s)
{
	if (s[0] == '#')
		return true;
	return strchr("+&!", s[0]) == NULL && irc_is_channel(conn, s);
}

/* MacIRC: the #channel (by conn's channel types) at or just before
   offset in te, into out; false if there isn't one */
static bool
chatter_channel_at(TEHandle te, short offset, struct irc_connection *conn,
  char *out, size_t size)
{
	Handle h = (*te)->hText;
	short len = (*te)->teLength, start, end, n;
	char *text;

	if (h == NULL || len == 0)
		return false;
	text = *h;
	/* the word under the click (a click just after it counts) */
	if (offset >= len || !chan_char(text[offset]))
		offset--;
	if (offset < 0 || offset >= len || !chan_char(text[offset]))
		return false;
	for (start = offset; start > 0 && chan_char(text[start - 1]); start--)
		;
	for (end = offset; end < len && chan_char(text[end]); end++)
		;
	/* it starts at the channel prefix ("(#mac)" is #mac) */
	while (start < end && strchr("(<[\"'", text[start]))
		start++;
	/* without punctuation that ends a sentence */
	while (end > start && strchr(".,!?:;)>]\"'", text[end - 1]))
		end--;
	n = end - start;
	if (n < 2 || n >= (short)size || !link_channel(conn, text + start))
		return false;
	memcpy(out, text + start, n);
	out[n] = '\0';
	return true;
}

void
chatter_mouse_down(struct focusable *focusable, EventRecord *event)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab = chatter->current_tab, *ttab;
	Point p;
	Cell selected = { 0 }, now = { 0 }, t = { 0 };
	ControlHandle control;
	Rect r;
	short val, adj, ret, part, n;
	bool dclick;
	char nick[member_size(struct irc_user, nick) + 1];

	p = event->where;
	GlobalToLocal(&p);
	
	if (tab->nick_list) {
		HLock(tab->nick_list);
		r = (*(tab->nick_list))->rView;
		HUnlock(tab->nick_list);
		r.right += SCROLLBAR_WIDTH;
		if (PtInRect(p, &r)) {
			/* store what is selected now */
			LGetSelect(true, &selected, tab->nick_list);
			
			/* possibly highlight a new cell or scroll */
			dclick = LClick(p, event->modifiers, tab->nick_list);
			
			LGetSelect(true, &now, tab->nick_list);
			if (selected.v != now.v)
				LSetSelect(false, selected, tab->nick_list);

			if (dclick) {
				/* double-click, query this user (or focus existing) */
				n = sizeof(nick) - 2;
				LGetCell(&nick, &n, now, tab->nick_list);
				nick[n] = '\0';
				n = 0;
				if (nick[0] == '@' || nick[0] == '+')
					n = 1;
				chatter_add_tab(chatter, NULL, tab->conn, NULL, nick + n);
			}
			
			return;
		}
	}
	
	HLock(tab->messages_te);
	r = (*(tab->messages_te))->viewRect;
	if (PtInRect(p, &r)) {
		char chan[64];
		TEClick(p, ((event->modifiers & shiftKey) != 0), tab->messages_te);
		HLock(tab->messages_te);
		if ((*(tab->messages_te))->selStart !=
		  (*(tab->messages_te))->selEnd)
			TESetSelect(0, 0, chatter->input_te);
		else if (!(event->modifiers & shiftKey) && tab->conn &&
		  tab->conn->state == IRC_STATE_CONNECTED &&
		  chatter_channel_at(tab->messages_te,
		  (*(tab->messages_te))->selStart, tab->conn, chan,
		  sizeof(chan))) {
			/* MacIRC: a click on a #channel joins it */
			char cmd[80];
			HUnlock(tab->messages_te);
			snprintf(cmd, sizeof(cmd), "/join %s", chan);
			irc_process_input(tab->conn, tab->channel,
			  tab->query_nick[0] ? tab->query_nick : NULL, cmd);
			return;
		}
		HUnlock(tab->messages_te);
		return;
	}
	HUnlock(tab->messages_te);
	
	HLock(chatter->input_te);
	r = (*(chatter->input_te))->viewRect;
	if (PtInRect(p, &r)) {
		TEClick(p, ((event->modifiers & shiftKey) != 0),
		 chatter->input_te);
		HLock(chatter->input_te);
		if ((*(chatter->input_te))->selStart !=
		  (*(chatter->input_te))->selEnd)
			TESetSelect(0, 0, tab->messages_te);
		HUnlock(chatter->input_te);
		return;
	}
	HUnlock(chatter->input_te);
	
	SLIST_FOREACH(ttab, &chatter->tabs_list, list) {
		if (PtInRect(p, &ttab->label_rect)) {
			chatter_focus_tab(chatter, ttab);
			return;
		}
	}

	switch (part = FindControl(p, chatter->win, &control)) {
	case inUpButton:
	case inDownButton:
	case inPageUp:
	case inPageDown:
		if (control != tab->messages_scroller)
			break;
		SetTrackControlTE(tab->messages_te);
		TrackControl(control, p, TrackMouseDownInControl);
		break;
	case inThumb:
		val = GetCtlValue(control);
		if (TrackControl(control, p, 0L) == 0)
			break;
		adj = val - GetCtlValue(control);
		if (adj != 0) {
			val -= adj;
			if (control == tab->messages_scroller)
				TEScroll(0, adj * TEGetHeight(0, 0, tab->messages_te),
				  tab->messages_te);
			SetCtlValue(control, val);
		}
		break;
	}
}

void
chatter_resize(struct focusable *focusable, EventRecord *event)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *ttab;
	RgnHandle savergn;
	Rect bounds;
	long newsize, width, height;
	
	bounds.left = 100;
	bounds.top = 100;
	bounds.right = screenBits.bounds.right;
	bounds.bottom = screenBits.bounds.bottom;
	
	newsize = GrowWindow(focusable->win, event->where, &bounds);
	
	height = HiWord(newsize);
	width = LoWord(newsize);
	InvalRect(&chatter->win->portRect);
	SizeWindow(focusable->win, width, height, true);
	EraseRect(&chatter->win->portRect);
	
	/* update each tab that isn't the current one */
	savergn = NewRgn();
	GetClip(savergn);
	/* create an empty clip region so all TE updates are hidden */
	ClipRect(&zerorect);
	
	SLIST_FOREACH(ttab, &chatter->tabs_list, list) {
		if (ttab == chatter->current_tab)
			continue;
			
		chatter_layout_tab(chatter, ttab, NULL, false);
		HLock(ttab->messages_te);
		TEUpdate(&(*(ttab->messages_te))->viewRect, ttab->messages_te);
		HUnlock(ttab->messages_te);
		chatter_autoscroll(chatter, ttab->messages_te,
		  ttab->messages_scroller, true);
	}

	/* resume normal drawing */
	SetClip(savergn);
	DisposeRgn(savergn);
	
	/* update the current tab as-is */
	chatter_use_shadow(chatter);
	chatter_layout(chatter, false, NULL);
	HLock(chatter->current_tab->messages_te);
	TEUpdate(&(*(chatter->current_tab->messages_te))->viewRect,
	  chatter->current_tab->messages_te);
	HUnlock(chatter->current_tab->messages_te);
	TEPinScroll(0, SHRT_MAX, chatter->current_tab->messages_te);
	TEPinScroll(0, -SHRT_MAX, chatter->current_tab->messages_te);
	chatter_autoscroll(chatter, chatter->current_tab->messages_te,
	  chatter->current_tab->messages_scroller, true);
	chatter_update(focusable, NULL);
	chatter_reveal_shadow(chatter);
	
	ValidRect(&chatter->win->portRect);
}

bool
chatter_menu(struct focusable *focusable, short menu, short item)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab = chatter->current_tab, *ttab;

	switch (menu) {
	case EDIT_MENU_ID:
		switch (item) {
		case EDIT_MENU_CUT_ID:
			TECut(chatter->input_te);
			return true;
		case EDIT_MENU_COPY_ID:
			HLock(chatter->input_te);
			HLock(tab->messages_te);
			if ((*(chatter->input_te))->selStart !=
			  (*(chatter->input_te))->selEnd)
				TECopy(chatter->input_te);
			else if ((*(tab->messages_te))->selStart !=
			  (*(tab->messages_te))->selEnd)
				TECopy(tab->messages_te);
			HUnlock(tab->messages_te);
			HUnlock(chatter->input_te);
			return true;
		case EDIT_MENU_PASTE_ID:
			TEPaste(chatter->input_te);			
			return true;
		}
		break;
	case VIEW_MENU_ID:
		switch (item) {
		case VIEW_MENU_PREV_TAB_ID: {
			struct chatter_tab *last_tab = NULL;
			
			SLIST_FOREACH(ttab, &chatter->tabs_list, list) {
				if (ttab == tab) {
					if (last_tab != NULL) {
						chatter_use_shadow(chatter);
						chatter_focus_tab(chatter, last_tab);
						chatter_reveal_shadow(chatter);
					}
					/* TODO: otherwise wrap around to last tab? */
					break;
				}
				last_tab = ttab;
			}
			return true;
		}
		case VIEW_MENU_NEXT_TAB_ID:
			if ((ttab = SLIST_NEXT(tab, list))) {
				chatter_use_shadow(chatter);
				chatter_focus_tab(chatter, ttab);
				chatter_reveal_shadow(chatter);
			}
			/* TODO: otherwise wrap around to first tab? */
			return true;
		case VIEW_MENU_CLOSE_ID:
			if (chatter->current_tab->query_nick[0] ||
			  chatter->current_tab->channel)
				chatter_close_tab(chatter, chatter->current_tab);
			return true;
		}
	}
	
	return false;
}

void
chatter_update_menu(struct focusable *focusable)
{
	struct chatter *chatter = (struct chatter *)(focusable->cookie);
	struct chatter_tab *tab;
	
	/* MacIRC: check before use; this is called while the window is being
	   set up, before focusable->cookie is set */
	if (!chatter || !chatter->current_tab)
		return;
	tab = chatter->current_tab;
		
	HLock(chatter->input_te);
	HLock(tab->messages_te);

	if (chatter->current_tab == SLIST_FIRST(&chatter->tabs_list))
		DisableItem(view_menu, VIEW_MENU_PREV_TAB_ID);
	else
		EnableItem(view_menu, VIEW_MENU_PREV_TAB_ID);
	
	if (SLIST_NEXT(chatter->current_tab, list))
		EnableItem(view_menu, VIEW_MENU_NEXT_TAB_ID);
	else
		DisableItem(view_menu, VIEW_MENU_NEXT_TAB_ID);
		
	if (chatter->current_tab->query_nick[0] ||
	  chatter->current_tab->channel)
		EnableItem(view_menu, VIEW_MENU_CLOSE_ID);
	else
		DisableItem(view_menu, VIEW_MENU_CLOSE_ID);

	EnableItem(window_menu, WINDOW_MENU_HIDE_ID);

	EnableItem(edit_menu, EDIT_MENU_PASTE_ID);

	if ((*(chatter->input_te))->selStart != (*(chatter->input_te))->selEnd) {
		EnableItem(edit_menu, EDIT_MENU_CUT_ID);
		EnableItem(edit_menu, EDIT_MENU_COPY_ID);
		goto done;
	}

	if ((*(tab->messages_te))->selStart != (*(tab->messages_te))->selEnd) {
		DisableItem(edit_menu, EDIT_MENU_CUT_ID);
		EnableItem(edit_menu, EDIT_MENU_COPY_ID);
		goto done;
	}

	DisableItem(edit_menu, EDIT_MENU_CUT_ID);
	DisableItem(edit_menu, EDIT_MENU_COPY_ID);
	
done:
	HUnlock(tab->messages_te);
	HUnlock(chatter->input_te);
}

void
chatter_handle_key(struct chatter *chatter, EventRecord *event)
{
	struct chatter_tab *tab = chatter->current_tab, *ttab;
	TERec *te;
	short n;
	char k;
	
	k = (event->message & charCodeMask);

	if ((event->modifiers & cmdKey) != 0) {
		/* cmd+number focuses that tab */
		if (k >= '1' && k <= '9') {
			n = 0;
			SLIST_FOREACH(ttab, &chatter->tabs_list, list) {
				if (n == (k - '1')) {
					chatter_use_shadow(chatter);
					chatter_focus_tab(chatter, ttab);
					chatter_reveal_shadow(chatter);
					break;
				}
				n++;
			}
		}
		return;
	}
	
	if (k == '\t') {
		chatter_tab_complete(chatter);
		return;
	}
	
	if (chatter->tab_comp_input[0] != '\0') {
		chatter->tab_comp_input[0] = '\0';
		chatter->tab_comp_match[0] = '\0';
	}
	
	HLock(chatter->input_te);
	te = *(chatter->input_te);
	
	if (k == '\r') {
		if (te->teLength == 0) {
			HUnlock(chatter->input_te);
			return;
		}
		HLock(te->hText);
		memcpy(chatter->input, *(te->hText),
		  MIN(te->teLength, sizeof(chatter->input) - 1));
		HUnlock(te->hText);
		chatter->input[MIN(te->teLength, sizeof(chatter->input) - 1)] = '\0';
		EraseRect(&te->viewRect);
		chatter_set_input(chatter, "", 0);
		irc_process_input(tab->conn, tab->channel,
		  (tab->query_nick[0] ? tab->query_nick : NULL), chatter->input);
	} else if (te->teLength < IRC_MAX_MSG_SIZE - 1) {
		TEKey(k, chatter->input_te);
		TESelView(chatter->input_te);
	} else
		SysBeep(10);
		
	HUnlock(chatter->input_te);
}

struct chatter_tab *
chatter_find_tab_in(struct chatter *chatter, struct irc_connection *conn,
  char *dest_tab)
{
	struct chatter_tab *tab;
	
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		if (conn != tab->conn)
			continue;
			
		if (dest_tab == NULL || dest_tab[0] == '\0') {
			/* connection tab */
			if (tab->channel == NULL && tab->query_nick[0] == '\0')
				return tab;
		} else if (tab->channel) {
			if (strcasecmp(tab->channel->name, dest_tab) == 0)
				return tab;
		} else if (tab->query_nick[0]) {
			if (strcasecmp(tab->query_nick, dest_tab) == 0)
				return tab;
		}
	}
	
	return NULL;
}

/* MacIRC: a connection's tab before it knows its connection: while
   connecting, a new server tab (added just before) has none yet; when
   reconnecting, the tab still has the old connection to the same server */
static struct chatter_tab *
chatter_pending_tab(struct chatter *chatter, struct irc_connection *conn)
{
	struct chatter_tab *tab;

	if (conn == NULL)
		return NULL;
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		if (tab->channel || tab->query_nick[0])
			continue;
		if (tab->conn == NULL)
			return tab;
	}
	SLIST_FOREACH(tab, &chatter->tabs_list, list) {
		if (tab->channel || tab->query_nick[0] || tab->conn == NULL)
			continue;
		if (tab->conn != conn && tab->conn->port == conn->port &&
		  tab->conn->hostname && conn->hostname &&
		  strcasecmp(tab->conn->hostname, conn->hostname) == 0)
			return tab;
	}
	return NULL;
}

/* MacIRC: the tab for conn and dest_tab (a channel, a nick, or NULL for the
   connection's own tab): in chatter first, then in any window */
struct chatter_tab *
chatter_find_tab(struct chatter *chatter, struct irc_connection *conn,
  char *dest_tab)
{
	struct chatter_tab *tab;
	struct chatter *w;

	if (chatter && (tab = chatter_find_tab_in(chatter, conn, dest_tab)))
		return tab;
	SLIST_FOREACH(w, &chatters_list, list) {
		if (w != chatter && (tab = chatter_find_tab_in(w, conn, dest_tab)))
			return tab;
	}
	return NULL;
}

/* MacIRC: the chat text font (File > Settings > Interface), and its
   line metrics in w */
void
chatter_font(WindowPtr w, short *font, short *size, short *ascent,
  short *height)
{
	GrafPtr old_port;
	FontInfo fi;
	short old_font, old_size;
	Str255 name;

	*font = CHATTER_FONT;
	if (settings.font_name[0]) {
		short n = strlen(settings.font_name);
		name[0] = n;
		memcpy(name + 1, settings.font_name, n);
		GetFNum(name, font);
		if (*font == 0 && !EqualString(name, "\pChicago", false, false))
			*font = CHATTER_FONT;	/* not installed */
	}
	*size = settings.font_size >= 6 && settings.font_size <= 24 ?
	  settings.font_size : CHATTER_FONT_SIZE;

	GetPort(&old_port);
	SetPort(w);
	old_font = w->txFont;
	old_size = w->txSize;
	TextFont(*font);
	TextSize(*size);
	GetFontInfo(&fi);
	TextFont(old_font);
	TextSize(old_size);
	SetPort(old_port);
	*ascent = fi.ascent;
	*height = fi.ascent + fi.descent + fi.leading;
}

/* MacIRC: a line's color: yours ($o), someone else's message ($m), a
   private one ($p), one mentioning you ($h, also bold), or else an
   event's, from the codes before "$/" */
static RGBColor
chatter_line_color(const char *buf, size_t len)
{
	size_t n;

	for (n = 0; n + 1 < len; n++) {
		if (buf[n] != '$')
			continue;
		switch (buf[++n]) {
		case 'o': return settings.col_own;
		case 'm': return settings.col_other;
		case 'p': return settings.col_priv;
		case 'h': return settings.col_priv;
		case '/': return settings.col_event;
		}
	}
	return settings.col_event;
}

/* MacIRC: a nick's color, the same every time: picked from colors that
   read well on white */
static RGBColor
nick_color(const char *nick, size_t len)
{
	static const RGBColor palette[] = {
		{ 0xB000, 0x0000, 0x0000 },	/* red */
		{ 0x0000, 0x7000, 0x0000 },	/* green */
		{ 0x0000, 0x0000, 0xC000 },	/* blue */
		{ 0x8000, 0x0000, 0x8000 },	/* purple */
		{ 0x0000, 0x7000, 0x7000 },	/* teal */
		{ 0xA000, 0x5000, 0x0000 },	/* brown */
		{ 0xC000, 0x0000, 0x6000 },	/* magenta */
		{ 0x3000, 0x5000, 0x9000 },	/* slate */
		{ 0x5000, 0x7000, 0x0000 },	/* olive */
		{ 0x6000, 0x3000, 0xA000 },	/* violet */
		{ 0xC000, 0x4000, 0x0000 },	/* orange */
		{ 0x0000, 0x5000, 0x5000 },	/* dark cyan */
	};
	unsigned short h = 0;
	size_t n;

	for (n = 0; n < len && nick[n] != '$'; n++)
		h = h * 31 + (unsigned char)nick[n];
	return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

/* MacIRC: starts a new style run at offset at, copying the current one
   (or reuses the current one if nothing is in it yet); NULL when out of
   room, and the style stays as it is */
static ScrpSTElement *
style_run(StScrpRec *rec, ScrpSTElement *cur, size_t *in_style, size_t at)
{
	ScrpSTElement *e = cur;

	if (*in_style > 0) {
		if (rec->scrpNStyles >= CHATTER_SCRAP_ELEMENTS)
			return NULL;
		e = &rec->scrpStyleTab[rec->scrpNStyles++];
		*e = *cur;
		*in_style = 0;
	}
	e->scrpStartChar = at;
	return e;
}

/* MacIRC: the 16 mIRC colors. White (0) is shown light gray: there are
   no background colors here, and white on white can't be read. */
static const RGBColor mirc_palette[16] = {
	{ 0xC000, 0xC000, 0xC000 }, { 0x0000, 0x0000, 0x0000 },
	{ 0x0000, 0x0000, 0x7F7F }, { 0x0000, 0x9393, 0x0000 },
	{ 0xFFFF, 0x0000, 0x0000 }, { 0x7F7F, 0x0000, 0x0000 },
	{ 0x9C9C, 0x0000, 0x9C9C }, { 0xFCFC, 0x7F7F, 0x0000 },
	{ 0xD0D0, 0xB0B0, 0x0000 }, { 0x0000, 0xFCFC, 0x0000 },
	{ 0x0000, 0x9393, 0x9393 }, { 0x0000, 0xD0D0, 0xD0D0 },
	{ 0x0000, 0x0000, 0xFCFC }, { 0xFFFF, 0x0000, 0xFFFF },
	{ 0x7F7F, 0x7F7F, 0x7F7F }, { 0xA0A0, 0xA0A0, 0xA0A0 },
};

/* reads up to two digits at buf[*n + 1...]; -1 if none */
static short
mirc_number(const char *buf, size_t len, size_t *n)
{
	short v = -1, i;

	for (i = 0; i < 2 && *n + 1 < len && buf[*n + 1] >= '0' &&
	  buf[*n + 1] <= '9'; i++) {
		(*n)++;
		v = (v < 0 ? 0 : v * 10) + (buf[*n] - '0');
	}
	return v;
}

/* MacIRC: an mIRC formatting code at buf[n] (bold, italic, underline,
   color, reset): changes the style; returns where the code ends */
static size_t
mirc_code(const char *buf, size_t len, size_t n, StScrpRec *rec,
  ScrpSTElement **ele, size_t *in_style, size_t at, RGBColor line_color)
{
	ScrpSTElement *e;
	unsigned char c = buf[n];
	short fg = -1;
	RGBColor color = line_color;
	bool set_color = false;

	if (c == 0x03) {
		fg = mirc_number(buf, len, &n);
		if (fg >= 0 && n + 2 < len && buf[n + 1] == ',' &&
		  buf[n + 2] >= '0' && buf[n + 2] <= '9') {
			n++;
			mirc_number(buf, len, &n);	/* background: not shown */
		}
		if (fg >= 0 && fg < 16)
			color = mirc_palette[fg];
		set_color = true;
	} else if (c == 0x04) {
		/* a hex color: skipped */
		short i;
		for (i = 0; i < 6 && n + 1 < len &&
		  isxdigit((unsigned char)buf[n + 1]); i++)
			n++;
		return n;
	} else if (c == 0x11 || c == 0x16 || c == 0x1E)
		return n;		/* monospace, reverse, strikethrough */

	if (!settings.mirc_colors)
		return n;		/* turned off: the codes are just removed */
	if ((e = style_run(rec, *ele, in_style, at)) == NULL)
		return n;
	*ele = e;
	switch (c) {
	case 0x02:
		e->scrpFace ^= bold;
		break;
	case 0x1D:
		e->scrpFace ^= italic;
		break;
	case 0x1F:
		e->scrpFace ^= underline;
		break;
	case 0x0F:
		e->scrpFace = 0;
		e->scrpColor = line_color;
		break;
	case 0x03:
		if (set_color)
			e->scrpColor = color;
		break;
	}
	return n;
}

size_t
chatter_printf(struct chatter *chatter, struct irc_connection *conn,
  char *dest_tab, const char *format, ...)
{
	static char buf[600], buf_out[600], conv_buf[601];
	struct chatter_tab *tab = chatter->current_tab, *ttab;
	StScrpRec *scrp_rec;
	ScrpSTElement *scrp_ele, *prev_scrp_ele;
	RgnHandle savergn;
	GrafPtr old_port;
	va_list argptr;
	size_t len, n, buf_out_len, in_this_style;
	ScrpSTElement *e, link_saved;
	RGBColor line_color;
	size_t link_end = 0;
	bool in_link = false, mention = false;
	short font, size, ascent;
	unsigned long now;
	DateTimeRec dt;
	short line_height = 0;
	bool stop_formatting = false, had_activity;

	GetDateTime(&now);

	len = 0;
	
	tab = chatter_find_tab(chatter, conn, dest_tab);
	/* MacIRC: no tab for it (a notice from NickServ, say): the
	   connection's own tab, in the server window */
	if (tab == NULL && dest_tab && dest_tab[0])
		tab = chatter_find_tab(chatter, conn, NULL);
	if (tab == NULL)
		tab = chatter_pending_tab(chatter, conn);
	if (tab == NULL) {
		tab = SLIST_FIRST(&chatter->tabs_list);
		if (tab == NULL)
			panic("chatter_printf: no tab for %s", dest_tab);
	}
	chatter = tab->chatter;		/* MacIRC: the tab's own window */
	
	had_activity = tab->have_activity;
	
	HLock(tab->messages_te);
	if ((*(tab->messages_te))->teLength > 0) {
		buf[0] = '\r';
		len++;
	}
	
	/* MacIRC: the Toolbox's own date conversion; the C library's
	   localtime/strftime expect Unix time and time zone settings that
	   classic Mac OS doesn't have */
	if (settings.timestamps) {
		SecondsToDate(now, &dt);
		len += snprintf(buf + len, sizeof(buf) - len, "$B[%02d:%02d]$0 ",
		  dt.hour, dt.minute);
	}
	dlog("printf: formatting");
	  
	va_start(argptr, format);
	len += vsnprintf(buf + len, sizeof(buf) - len, format, argptr);
	va_end(argptr);

	dlog("printf: converting");
	len = utf8_to_macroman_string(buf, len, conv_buf);
	dlog("printf: converted %d", (int)len);

	if (scrp_rec_h == NULL) {
		scrp_rec_h = xNewHandle(4 + (20 * CHATTER_SCRAP_ELEMENTS));
		HLock(scrp_rec_h);
		memset(*scrp_rec_h, 0, (4 + (20 * CHATTER_SCRAP_ELEMENTS)));
	} else
		HLock(scrp_rec_h);
	
	chatter_font(chatter->win, &font, &size, &ascent, &line_height);
	line_color = chatter_line_color(conv_buf, len);
	mention = strstr(conv_buf, "$h") != NULL &&
	  strstr(conv_buf, "$h") < (strstr(conv_buf, "$/") ?
	  strstr(conv_buf, "$/") : conv_buf + len);

	scrp_rec = (StScrpRec *)(*scrp_rec_h);
	scrp_rec->scrpNStyles = 1;
	scrp_ele = &scrp_rec->scrpStyleTab[0];
	scrp_ele->scrpStartChar = 0;
	scrp_ele->scrpHeight = line_height;
	scrp_ele->scrpAscent = ascent;
	scrp_ele->scrpFont = font;
	scrp_ele->scrpSize = size;
	scrp_ele->scrpFace = 0;
	scrp_ele->scrpColor = line_color;

	for (n = 0, buf_out_len = 0, in_this_style = 0; n < len; n++) {
		unsigned char c = conv_buf[n];

		if (!stop_formatting && c == '$') {
			c = conv_buf[++n];
			/* MacIRC: a new style run, unless out of room */
			if ((e = style_run(scrp_rec, scrp_ele, &in_this_style,
			  buf_out_len)) == NULL)
				continue;
			scrp_ele = e;
			switch (c) {
			case 'B':
				scrp_ele->scrpFace |= bold | condense;
				break;
			case 'U':
				scrp_ele->scrpFace |= underline;
				break;
			case 's':
				scrp_ele->scrpSize--;
				break;
			case 'S':
				scrp_ele->scrpSize++;
				break;
			case 'k':
				/* MacIRC: the nick that follows, in its own color */
				if (settings.nick_colors)
					scrp_ele->scrpColor = nick_color(conv_buf + n + 1,
					  len - n - 1);
				break;
			case 'c':
				scrp_ele->scrpColor = line_color;
				break;
			case '/':
				stop_formatting = true;
				/* FALLTHROUGH */
			case '0':
				scrp_ele->scrpHeight = line_height;
				scrp_ele->scrpAscent = ascent;
				scrp_ele->scrpFont = font;
				scrp_ele->scrpSize = size;
				scrp_ele->scrpFace = 0;
				scrp_ele->scrpColor = line_color;
				/* MacIRC: a mention's message in bold */
				if (c == '/' && mention)
					scrp_ele->scrpFace = bold;
				break;
			}
			continue;
		}
		/* MacIRC: a #channel in what people typed: a link (a click
		   joins it) */
		if (stop_formatting && in_link && n == link_end) {
			in_link = false;
			if ((e = style_run(scrp_rec, scrp_ele, &in_this_style,
			  buf_out_len)) != NULL) {
				scrp_ele = e;
				scrp_ele->scrpFace = link_saved.scrpFace;
				scrp_ele->scrpColor = link_saved.scrpColor;
			}
		}
		if (stop_formatting && !in_link && link_channel(conn,
		  conv_buf + n) && (buf_out_len == 0 ||
		  strchr(" (<[\"'", buf_out[buf_out_len - 1]))) {
			size_t end = n;
			while (end < len && chan_char(conv_buf[end]) &&
			  (unsigned char)conv_buf[end] >= ' ')
				end++;
			while (end > n && strchr(".,!?:;)>]\"'",
			  conv_buf[end - 1]))
				end--;
			if (end - n >= 2 && (e = style_run(scrp_rec, scrp_ele,
			  &in_this_style, buf_out_len)) != NULL) {
				RGBColor link = { 0, 0, 0xDDDD };
				link_saved = *e;
				scrp_ele = e;
				scrp_ele->scrpFace |= underline;
				scrp_ele->scrpColor = link;
				in_link = true;
				link_end = end;
			}
		}
		if (stop_formatting && (c == 0x02 || c == 0x03 || c == 0x04 ||
		  c == 0x0F || c == 0x11 || c == 0x16 || c == 0x1D ||
		  c == 0x1E || c == 0x1F)) {
			/* MacIRC: mIRC formatting in what people typed */
			n = mirc_code(conv_buf, len, n, scrp_rec, &scrp_ele,
			  &in_this_style, buf_out_len, line_color);
			continue;
		}
		buf_out[buf_out_len++] = c;
		in_this_style++;
	}
	
	if (!buf_out_len) {
		HUnlock(scrp_rec_h);
		HUnlock(tab->messages_te);
		return 0;
	}
	
	/* check for TE overflow */
	
	/* too many lines */
	if ((*(tab->messages_te))->nLines >=
	  (nitems((*(tab->messages_te))->lineStarts) - 10))
		goto te_overflow;
		
	/* too many characters */
	if ((*(tab->messages_te))->teLength >= (SHRT_MAX - 500))
		goto te_overflow;
		
	/* rect of all lines is too tall */
	if ((*(tab->messages_te))->nLines * line_height >= (SHRT_MAX - 100))
		goto te_overflow;
	
	goto no_overflow;
	
te_overflow:
	savergn = NewRgn();
	GetClip(savergn);
	/* create an empty clip region so all TE updates are hidden */
	ClipRect(&zerorect);
	
	/* select some lines at the start, delete them */
	TESetSelect(0, (*(tab->messages_te))->lineStarts[5], tab->messages_te);
	TEDelete(tab->messages_te);
	
	/* scroll up, causing a repaint */
	TEPinScroll(0, SHRT_MAX, tab->messages_te);
	
	/* then scroll back down to what it looked like before we did anything */
	TEPinScroll(0, -SHRT_MAX, tab->messages_te);

	/* resume normal drawing */
	SetClip(savergn);
	DisposeRgn(savergn);

no_overflow:
	GetPort(&old_port);
	SetPort(chatter->win);

	if (chatter->current_tab != tab) {
		savergn = NewRgn();
		GetClip(savergn);
		/* create an empty clip region so all TE updates are hidden */
		ClipRect(&zerorect);
	}

	dlog("printf: insert %d styles %d", (int)buf_out_len, (int)scrp_rec->scrpNStyles);
	TESetSelect(SHRT_MAX, SHRT_MAX, tab->messages_te);
	TEStylInsert(buf_out, buf_out_len, scrp_rec_h, tab->messages_te);
	dlog("printf: inserted");
	HUnlock(scrp_rec_h);
	HUnlock(tab->messages_te);
	
	chatter_autoscroll(chatter, tab->messages_te, tab->messages_scroller,
	  false);
		
	if (chatter->current_tab == tab) {
		tab->have_activity = false;
	} else {
		/* resume normal drawing */
		SetClip(savergn);
		DisposeRgn(savergn);
		
		if (!had_activity && !tab->ignore_activity) {
			tab->have_activity = true;
			chatter_draw_tab_bar(chatter);
		}
	}
	SetPort(old_port);
	
	return buf_out_len;
}

/* MacIRC: Settings changed: the chat text in every window takes the new
   font and size (colors apply to new lines) */
void
chatter_apply_settings(void)
{
	struct chatter *w;
	struct chatter_tab *tab;
	TextStyle ts;
	GrafPtr old_port;
	short font, size, ascent, height;

	GetPort(&old_port);
	SLIST_FOREACH(w, &chatters_list, list) {
		chatter_font(w->win, &font, &size, &ascent, &height);
		SetPort(w->win);
		SLIST_FOREACH(tab, &w->tabs_list, list) {
			short start = (*tab->messages_te)->selStart;
			short end = (*tab->messages_te)->selEnd;
			memset(&ts, 0, sizeof(ts));
			ts.tsFont = font;
			ts.tsSize = size;
			TESetSelect(0, SHRT_MAX, tab->messages_te);
			TESetStyle(doFont | doSize, &ts, false, tab->messages_te);
			TESetSelect(start, end, tab->messages_te);
			TECalText(tab->messages_te);
			chatter_autoscroll(w, tab->messages_te,
			  tab->messages_scroller, true);
		}
		InvalRect(&w->win->portRect);
	}
	SetPort(old_port);
}

void
chatter_autoscroll(struct chatter *chatter, TEHandle te,
  ControlHandle scroller, bool force)
{
	/* only scroll down if we're already at the last line */
	if (force || GetCtlValue(scroller) == GetCtlMax(scroller)) {
		TEPinScroll(0, -SHRT_MAX, te);
		SetCtlValue(scroller, GetCtlMax(scroller));
	}
	
	UpdateScrollbarForTE(chatter->win, scroller, te, false);
}

void
chatter_clear_messages(struct chatter *chatter, struct chatter_tab *tab)
{
	RgnHandle savergn;

	savergn = NewRgn();
	GetClip(savergn);
	ClipRect(&zerorect);
	
	TESetText(NULL, 0, tab->messages_te);
	
	/* scroll up, causing a repaint */
	TEPinScroll(0, SHRT_MAX, tab->messages_te);
	
	/* then scroll back down to what it looked like before we did anything */
	TEPinScroll(0, -SHRT_MAX, tab->messages_te);

	chatter_autoscroll(chatter, tab->messages_te, tab->messages_scroller,
	  true);

	SetClip(savergn);
	DisposeRgn(savergn);
	
	if (tab == chatter->current_tab) {
		chatter_update(chatter->focusable, NULL);
		ValidRect(&chatter->win->portRect);
	}
}

void
chatter_close_tab(struct chatter *chatter, struct chatter_tab *tab)
{
	struct chatter_tab *ttab = NULL, *next_tab = NULL;
	struct irc_connection *conn = NULL;
	struct irc_channel *channel = NULL;
  	short n;
  	
  	if (!tab)
  		return;

	conn = tab->conn;
	if (tab->channel)
		channel = tab->channel;
	
	SLIST_FOREACH(ttab, &chatter->tabs_list, list) {
		if (ttab->conn != tab->conn)
			continue;
		
		if (tab != ttab)
			next_tab = ttab;
	}
	
	chatter_use_shadow(chatter);
	
	if (tab->nick_list)
		LDispose(tab->nick_list);
	DisposeControl(tab->messages_scroller);
	TEDispose(tab->messages_te);
	SLIST_REMOVE(&chatter->tabs_list, tab, chatter_tab, list);
	chatter->ntabs--;

	if (chatter->current_tab == tab)
		chatter->current_tab = NULL;
	
	xfree(&tab);
	
	if (channel)
		irc_part_channel(conn, channel);

	if (chatter->child && chatter->ntabs == 0) {
		/* MacIRC: its window goes with it (unless its close box is
		   already closing it) */
		chatter_reveal_shadow(chatter);
		if (!chatter->closing)
			chatter_dispose_window(chatter, false);
		return;
	}
	
	if (next_tab == NULL) {
		chatter_draw_tab_bar(chatter);
		chatter_update_menu(chatter->focusable);
	} else
		chatter_focus_tab(chatter, next_tab);
	
	chatter_reveal_shadow(chatter);
	if (chatter->shadow_refcnt == 0)
		chatter_update_titlebar(chatter);
}

void
chatter_sync_nick_list(struct chatter *chatter, struct irc_channel *channel)
{
	size_t n, i, j, tj, ops, voices;
	short ret, cellv;
	struct irc_channel_nick *nick = NULL;
	struct chatter_tab *tab;
	
	tab = chatter_find_tab(chatter, channel->connection, channel->name);
	if (!tab)
		return;
	
	userlist_changed();
	if (tab->nick_list) {
		LDoDraw(false, tab->nick_list);
		LDelRow(0, 0, tab->nick_list);
	}
	
	if (channel) {
		cellv = 0;
		ops = voices = 0;
		nick = &channel->nicks[channel->first_nick];
		while (nick) {
			if (irc_nick_is_op(channel->connection, nick->flags))
				ops++;
			else if (irc_nick_is_voice(channel->connection,
			  nick->flags))
				voices++;
			
			if (tab->nick_list)
				chatter_insert_to_nick_list(chatter, channel, nick,
				  cellv);
				
			cellv++;
			
			if (nick->next_nick == -1)
				break;
			nick = &channel->nicks[nick->next_nick];
		}
		
		tab->ignore_activity = true;
		chatter_printf(chatter, channel->connection, channel->name,
		  "$B%s$0: Total of $B%ld$0 nick%s $B(%ld$0 op%s, $B%ld$0 "
		  "voice%s$B)$0",
		  channel->name, channel->nnicks,
		  channel->nnicks == 1 ? "" : "s",
		  ops, ops == 1 ? "" : "s",
		  voices, voices == 1 ? "" : "s");
		tab->ignore_activity = false;
	}
	
	if (tab->nick_list) {
		LDoDraw(true, tab->nick_list);
		if (tab == chatter->current_tab) {
			HLock(tab->nick_list);
			InvalRect(&(*(tab->nick_list))->rView);
			HUnlock(tab->nick_list);
		}
	}
}

void
chatter_insert_to_nick_list(struct chatter *chatter,
  struct irc_channel *channel, struct irc_channel_nick *nick, short pos)
{
	Cell cell = { 0, 0 };
	struct irc_channel_nick tnick;
	struct chatter_tab *tab;
  	short j = 0;
	
	tab = chatter_find_tab(chatter, channel->connection, channel->name);
	if (!tab)
		return;
	
	if ((tnick.nick[0] = irc_nick_prefix(channel->connection,
	  nick->flags)))
		j++;
	
	userlist_changed();
	if (!tab->nick_list)
		return;
	cell.v = pos;
	j += strlcpy(tnick.nick + j, nick->nick, sizeof(tnick.nick) - j);
	LAddRow(1, cell.v, tab->nick_list);
	LSetCell(&tnick.nick, j, cell, tab->nick_list);
}

void
chatter_remove_from_nick_list(struct chatter *chatter,
  struct irc_channel *channel, struct irc_channel_nick *nick, short pos)
{
	struct chatter_tab *tab;
	
	tab = chatter_find_tab(chatter, channel->connection, channel->name);
	if (!tab)
		return;
	
	userlist_changed();
	if (!tab->nick_list)
		return;
	if (pos == -1) {
		/* TODO: find nick in list */
	}
	
	LDelRow(1, pos, tab->nick_list);
}

void
chatter_use_shadow(struct chatter *chatter)
{
	if (++chatter->shadow_refcnt != 1 || chatter->color)
		return;
		
	dlog("use_shadow: rowBytes %d base %lx win rowBytes %x", chatter->shadow.rowBytes, (long)chatter->shadow.baseAddr, (unsigned)thePort->portBits.rowBytes);
	shadow_cur_bits = thePort->portBits;
	
	SetRect(&chatter->shadow.bounds, 0, 0,
	  chatter->win->portRect.right - chatter->win->portRect.left,
	  chatter->win->portRect.bottom - chatter->win->portRect.top);
	SetPortBits(&chatter->shadow);
	dlog("use_shadow: CopyBits");
	CopyBits(&chatter->win->portBits, &chatter->shadow,
	  &chatter->shadow.bounds, &chatter->shadow.bounds, srcCopy, nil);
}

void
chatter_reveal_shadow(struct chatter *chatter)
{
	if (--chatter->shadow_refcnt != 0 || chatter->color)
		return;
		
	SetPortBits(&shadow_cur_bits);
	CopyBits(&chatter->shadow, &chatter->win->portBits,
	  &chatter->shadow.bounds, &chatter->shadow.bounds, srcCopy, nil);
	ValidRect(&chatter->win->portRect);
}

bool
chatter_tab_complete(struct chatter *chatter)
{
	TERec *te;
	size_t size;
	long n;
	struct irc_channel *channel;
	struct irc_channel_nick *nick;
	char *skip_until = NULL;
	
	if (!chatter->current_tab || !chatter->current_tab->channel)
		return false;
	
	if (chatter->tab_comp_input[0] == '\0') {
		/* new search, store original input */
		HLock(chatter->input_te);
		te = *(chatter->input_te);
		HLock(te->hText);
		size = MIN(te->teLength, sizeof(chatter->tab_comp_input) - 1);
		memcpy(chatter->tab_comp_input, *(te->hText), size);
		chatter->tab_comp_input[size] = '\0';
	} else
		size = strlen(chatter->tab_comp_input);

	/* if previous match, skip nicks in chain until we see it again */
	if (chatter->tab_comp_match[0] != '\0')
		skip_until = chatter->tab_comp_match;

	channel = chatter->current_tab->channel;
	nick = &channel->nicks[channel->first_nick];
	while (nick) {
		if (strncasecmp(nick->nick, chatter->tab_comp_input, size) != 0)
			goto next_nick;

		/* but don't let us win */
		if (strcasecmp(nick->nick, channel->connection->nick) == 0)
			goto next_nick;

		/* if we had a last match, skip until we see it again */
		if (skip_until) {
			if (strcmp(nick->nick, skip_until) == 0)
				skip_until = NULL;
			goto next_nick;
		}

		strlcpy(chatter->tab_comp_match, nick->nick,
		  sizeof(chatter->tab_comp_match));
		size = snprintf(chatter->input, sizeof(chatter->input), "%s: ",
		  nick->nick);
		chatter_set_input(chatter, chatter->input, size);
		return true;

next_nick:
		if (nick->next_nick == -1)
			break;
		nick = &channel->nicks[nick->next_nick];
	}

	/* no match (or cycled through all matches), return to original input */
	if (chatter->tab_comp_match[0] != '\0') {
		chatter_set_input(chatter, chatter->tab_comp_input,
		  strlen(chatter->tab_comp_input));
		chatter->tab_comp_match[0] = chatter->tab_comp_input[0] = '\0';
	}
	
	return false;
}