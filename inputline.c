/*
 * MacIRC: the Input Line. See inputline.h.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <stdio.h>
#include "chatter.h"
#include "irc.h"
#include "inputline.h"
#include "util.h"
#include "winpos.h"

#define IL_HEIGHT	46
#define IL_MARGIN	6
#define IL_BTN_W	22
#define IL_BTN_H	16

/* IRC formatting codes the buttons insert */
#define IRC_BOLD	0x02
#define IRC_UNDERLINE	0x1F
#define IRC_REVERSE	0x16

static struct {
	struct focusable *focusable;
	WindowPtr win;
	TEHandle te;
	Rect te_frame;
	ControlHandle btn_bold, btn_under, btn_rev;
	char label[160];
} il;

static void il_update(struct focusable *f, EventRecord *e);
static void il_mouse_down(struct focusable *f, EventRecord *e);
static void il_idle(struct focusable *f, EventRecord *e);
static bool il_menu(struct focusable *f, short menu, short item);
static void il_update_menu(struct focusable *f);
static bool il_quit(struct focusable *f);
static short il_wait_type(struct focusable *f);

void
inputline_init(void)
{
	Rect bounds, r;
	short w;

	il.focusable = xmalloczero(sizeof(struct focusable));
	if (il.focusable == NULL)
		return;

	bounds = screenBits.bounds;
	bounds.left += 4;
	bounds.right -= 4;
	bounds.bottom -= 34;     /* above the Control Strip */
	bounds.top = bounds.bottom - IL_HEIGHT;
	{
		Rect saved;
		if (winpos_get("input", &saved)) {	/* where it was */
			bounds = saved;
			bounds.bottom = bounds.top + IL_HEIGHT;
		}
	}
	il.win = NewWindow(0L, &bounds, "\pInput Line", true, noGrowDocProc,
	  (WindowPtr)-1L, false, 0);
	if (il.win == NULL)
		return;
	SetPort(il.win);
	TextFont(applFont);
	TextSize(CHATTER_FONT_SIZE);
	w = il.win->portRect.right - il.win->portRect.left;

	/* the text field across the top */
	SetRect(&il.te_frame, IL_MARGIN, 5, w - IL_MARGIN, 21);
	r = il.te_frame;
	InsetRect(&r, 3, 2);
	{
		Rect dest = r;
		dest.right = r.left + 2000;     /* one long line that scrolls */
		il.te = TENew(&dest, &r);
	}
	(*il.te)->crOnly = -1;
	TEAutoView(true, il.te);
	TEActivate(il.te);

	/* bold, underline and reverse buttons along the bottom */
	SetRect(&r, IL_MARGIN, 26, IL_MARGIN + IL_BTN_W, 26 + IL_BTN_H);
	il.btn_bold = NewControl(il.win, &r, "\pB", true, 0, 0, 1, pushButProc, 0);
	OffsetRect(&r, IL_BTN_W + 4, 0);
	il.btn_under = NewControl(il.win, &r, "\pU", true, 0, 0, 1, pushButProc, 0);
	OffsetRect(&r, IL_BTN_W + 4, 0);
	il.btn_rev = NewControl(il.win, &r, "\pR", true, 0, 0, 1, pushButProc, 0);

	il.focusable->win = il.win;
	il.focusable->cookie = &il;
	il.focusable->update = il_update;
	il.focusable->mouse_down = il_mouse_down;
	il.focusable->key_down = inputline_key;
	il.focusable->idle = il_idle;
	il.focusable->menu = il_menu;
	il.focusable->update_menu = il_update_menu;
	il.focusable->quit = il_quit;
	il.focusable->wait_type = il_wait_type;
	il.focusable->visible = true;
	focusable_add(il.focusable);
}

/* the channel or private chat (or console) the Input Line sends to: the
   frontmost chat window's current tab */
/* the channel or private chat (or console) the Input Line sends to: the
   frontmost chat window's current tab */
struct chatter *
inputline_target(void)
{
	struct chatter *c;
	WindowPtr w;

	/* MacIRC: the real stacking order, front to back (MacIRC's own list
	   of windows can be out of step with what's on screen) */
	for (w = FrontWindow(); w != NULL;
	    w = (WindowPtr)((WindowPeek)w)->nextWindow) {
		if (!((WindowPeek)w)->visible)
			continue;
		SLIST_FOREACH(c, &chatters_list, list) {
			if (c->win == w)
				return c;
		}
	}
	return NULL;
}

/* puts text in the Input Line, ready to finish and send */
void
inputline_set_text(const char *text)
{
	GrafPtr old;

	if (il.win == NULL)
		return;
	GetPort(&old);
	SetPort(il.win);
	TESetText((Ptr)text, strlen(text), il.te);
	TESetSelect(32767, 32767, il.te);
	EraseRect(&(*il.te)->viewRect);
	TEUpdate(&(*il.te)->viewRect, il.te);
	SetPort(old);
	SelectWindow(il.win);
}

static void
il_make_label(char *out, size_t len)
{
	struct chatter *c = inputline_target();
	struct chatter_tab *t = c ? c->current_tab : NULL;

	if (t == NULL || t->conn == NULL)
		snprintf(out, len, "Not connected");
	else if (t->channel)
		snprintf(out, len, "%s talking to %s on %s", t->conn->nick,
		  t->channel->name, t->conn->hostname);
	else if (t->query_nick[0])
		snprintf(out, len, "%s talking to %s on %s", t->conn->nick,
		  t->query_nick, t->conn->hostname);
	else
		snprintf(out, len, "%s on %s (commands only)", t->conn->nick,
		  t->conn->hostname);
}

static void
il_draw_label(void)
{
	Rect r;
	GrafPtr old;

	GetPort(&old);
	SetPort(il.win);
	SetRect(&r, IL_MARGIN + 3 * (IL_BTN_W + 4) + 6, 26,
	  il.win->portRect.right - IL_MARGIN, 26 + IL_BTN_H);
	EraseRect(&r);
	TextFont(geneva);
	TextSize(9);
	MoveTo(r.left, r.bottom - 4);
	DrawText(il.label, 0, strlen(il.label));
	TextFont(applFont);
	TextSize(CHATTER_FONT_SIZE);
	SetPort(old);
}

void
inputline_retarget(void)
{
	char label[sizeof(il.label)];

	if (il.win == NULL)
		return;
	il_make_label(label, sizeof(label));
	if (strcmp(label, il.label) != 0) {
		strlcpy(il.label, label, sizeof(il.label));
		il_draw_label();
	}
}

static void
il_update(struct focusable *f, EventRecord *e)
{
	Rect r;

	(void)f;
	if (e->what == activateEvt)
		return;
	EraseRect(&il.win->portRect);
	r = il.te_frame;
	FrameRect(&r);
	TEUpdate(&il.win->portRect, il.te);
	DrawControls(il.win);
	il_draw_label();
}

/* copies the Input Line's text and selection to the target window's
   (hidden) input field, or back */
static void
il_copy_te(TEHandle from, TEHandle to)
{
	short len, ss, se;
	Handle h;

	len = (*from)->teLength;
	ss = (*from)->selStart;
	se = (*from)->selEnd;
	h = (Handle)TEGetText(from);
	HLock(h);
	TESetText(*h, len, to);
	HUnlock(h);
	TESetSelect(ss, se, to);
}

void
inputline_key(struct focusable *from, EventRecord *event)
{
	struct chatter *target = inputline_target();
	char k = event->message & charCodeMask;
	GrafPtr old;

	(void)from;
	if (il.win == NULL)
		return;

	/* command keys, Tab (nick completion) and Return (send) are the chat
	   window's: hand it the text, let it act, and take the result back */
	if ((event->modifiers & cmdKey) || k == '\t' || k == '\r' || k == 3) {
		if (target == NULL) {
			if (k == '\r' || k == 3)
				SysBeep(10);
			return;
		}
		if (k == 3)
			event->message = (event->message & ~charCodeMask) | '\r';
		il_copy_te(il.te, target->input_te);
		GetPort(&old);
		SetPort(target->win);
		chatter_handle_key(target, event);
		SetPort(old);
		GetPort(&old);
		SetPort(il.win);
		il_copy_te(target->input_te, il.te);
		TESelView(il.te);
		EraseRect(&(*il.te)->viewRect);
		TEUpdate(&(*il.te)->viewRect, il.te);
		SetPort(old);
		inputline_retarget();
		return;
	}

	GetPort(&old);
	SetPort(il.win);
	if (k == 8 || (*il.te)->teLength < IRC_MAX_MSG_SIZE - 1) {
		TEKey(k, il.te);
		TESelView(il.te);
	} else
		SysBeep(10);
	SetPort(old);
}

static void
il_insert(char code)
{
	GrafPtr old;

	GetPort(&old);
	SetPort(il.win);
	TEKey(code, il.te);
	SetPort(old);
}

static void
il_mouse_down(struct focusable *f, EventRecord *e)
{
	Point p = e->where;
	ControlHandle c;

	(void)f;
	SetPort(il.win);
	GlobalToLocal(&p);
	if (PtInRect(p, &il.te_frame)) {
		TEClick(p, (e->modifiers & shiftKey) != 0, il.te);
		return;
	}
	if (FindControl(p, il.win, &c) && TrackControl(c, p, NULL)) {
		if (c == il.btn_bold)
			il_insert(IRC_BOLD);
		else if (c == il.btn_under)
			il_insert(IRC_UNDERLINE);
		else if (c == il.btn_rev)
			il_insert(IRC_REVERSE);
	}
}

static void
il_idle(struct focusable *f, EventRecord *e)
{
	GrafPtr old;

	(void)f;
	(void)e;
	GetPort(&old);
	SetPort(il.win);
	TEIdle(il.te);
	SetPort(old);
	inputline_retarget();
}

static bool
il_menu(struct focusable *f, short menu, short item)
{
	struct chatter *target = inputline_target();

	(void)f;
	if (menu == EDIT_MENU_ID) {
		SetPort(il.win);
		switch (item) {
		case EDIT_MENU_CUT_ID:
			TECut(il.te);
			return true;
		case EDIT_MENU_COPY_ID:
			if ((*il.te)->selStart != (*il.te)->selEnd)
				TECopy(il.te);
			else if (target && target->current_tab &&
			  (*target->current_tab->messages_te)->selStart !=
			  (*target->current_tab->messages_te)->selEnd)
				TECopy(target->current_tab->messages_te);
			return true;
		case EDIT_MENU_PASTE_ID:
			TEPaste(il.te);
			return true;
		}
	}
	/* View menu and the rest: the target window's */
	if (target && target->focusable->menu)
		return target->focusable->menu(target->focusable, menu, item);
	return false;
}

static void
il_update_menu(struct focusable *f)
{
	struct chatter *target = inputline_target();

	(void)f;
	if (target && target->focusable->update_menu)
		target->focusable->update_menu(target->focusable);
	EnableItem(edit_menu, EDIT_MENU_CUT_ID);
	EnableItem(edit_menu, EDIT_MENU_COPY_ID);
	EnableItem(edit_menu, EDIT_MENU_PASTE_ID);
}

static bool
il_quit(struct focusable *f)
{
	(void)f;
	winpos_remember("input", il.win);
	return true;
}

static short
il_wait_type(struct focusable *f)
{
	(void)f;
	return WAIT_TYPE_FOREGROUND;
}
