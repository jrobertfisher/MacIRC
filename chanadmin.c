/*
 * MacIRC: Admin > Channel Admin. For the channel in front: its topic, its
 * modes (with key and limit), and its ban, exception and invite lists.
 * Topic and modes are sent on Save; Add and Remove change a list at once.
 * The window asks the server for the channel's modes and lists as it
 * opens; the replies fill it in while it's open (chanadmin_numeric).
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stdint.h"
#include "chanadmin.h"
#include "chatter.h"
#include "irc.h"
#include "inputline.h"
#include "userlist.h"
#include "util.h"

#define CA_DLOG		144
enum {
	CA_SAVE = 1, CA_CANCEL, CA_TOPIC_LABEL, CA_TOPIC, CA_MODES_HEAD,
	CA_T, CA_N, CA_I, CA_M, CA_P, CA_S,
	CA_KEY_LABEL, CA_KEY, CA_LIMIT_LABEL, CA_LIMIT,
	CA_LISTS_HEAD, CA_BANS, CA_EXCEPTS, CA_INVITES,
	CA_LIST, CA_ADD, CA_REMOVE, CA_NOTE
};

#define MAX_MASKS	64
#define ROW_H		14

static const char mode_letters[] = "tnimps";	/* CA_T... in order */
static const char list_modes[] = "beI";		/* bans, exceptions, invites */
static const char *list_names[] = { "ban", "exception", "invite exception" };

static struct {
	DialogPtr dlg;
	ListHandle list;
	struct irc_connection *conn;
	char chan[64];
	short which;			/* 0 bans, 1 exceptions, 2 invites */
	char masks[3][MAX_MASKS][96];
	short nmasks[3];
	bool loading[3];		/* a list is arriving */
	/* what the server says the modes are */
	char modes[16];
	char key[64];
	char limit[12];
	bool touched;			/* modes or fields edited here */
} ca;

static Handle
item_handle(short n)
{
	short type;
	Handle h;
	Rect r;

	GetDialogItem(ca.dlg, n, &type, &h, &r);
	return h;
}

static Rect
item_rect(short n)
{
	short type;
	Handle h;
	Rect r;

	GetDialogItem(ca.dlg, n, &type, &h, &r);
	return r;
}

static void
set_text(short n, const char *s)
{
	Str255 p;

	p[0] = strlen(s) > 255 ? 255 : strlen(s);
	memcpy(p + 1, s, p[0]);
	SetDialogItemText(item_handle(n), p);
}

static void
get_text(short n, char *out, size_t size)
{
	Str255 p;
	size_t len;

	GetDialogItemText(item_handle(n), p);
	len = p[0] < size ? p[0] : size - 1;
	memcpy(out, p + 1, len);
	out[len] = '\0';
}

static void
set_check(short n, bool on)
{
	SetControlValue((ControlHandle)item_handle(n), on ? 1 : 0);
}

static bool
get_check(short n)
{
	return GetControlValue((ControlHandle)item_handle(n)) != 0;
}

/* the modes, key and limit, from what the server said */
static void
show_modes(void)
{
	short i;

	for (i = 0; mode_letters[i]; i++)
		set_check(CA_T + i, strchr(ca.modes, mode_letters[i]) != NULL);
	set_text(CA_KEY, ca.key);
	set_text(CA_LIMIT, ca.limit);
}

static void
fill_list(void)
{
	Cell c = { 0, 0 };
	short i;

	if (ca.list == NULL)
		return;
	LSetDrawingMode(false, ca.list);
	LDelRow(0, 0, ca.list);
	for (i = 0; i < ca.nmasks[ca.which]; i++) {
		LAddRow(1, i, ca.list);
		c.v = i;
		LSetCell(ca.masks[ca.which][i], strlen(ca.masks[ca.which][i]), c,
		  ca.list);
	}
	LSetDrawingMode(true, ca.list);
	{
		Rect r = item_rect(CA_LIST);
		InsetRect(&r, -1, -1);
		r.right += 16;
		InvalRect(&r);
	}
}

static void
show_which(short which)
{
	short i;

	ca.which = which;
	for (i = 0; i < 3; i++)
		SetControlValue((ControlHandle)item_handle(CA_BANS + i),
		  i == which);
	fill_list();
}

static short
selected_row(void)
{
	Cell c = { 0, 0 };

	if (ca.list && LGetSelect(true, &c, ca.list))
		return c.v;
	return -1;
}

static void
buttons(void)
{
	HiliteControl((ControlHandle)item_handle(CA_REMOVE),
	  selected_row() >= 0 ? 0 : 255);
}

static pascal void
draw_list(DialogPtr d, short n)
{
	Rect r = item_rect(CA_LIST);

	(void)d;
	(void)n;
	if (ca.list)
		LUpdate(((GrafPtr)ca.dlg)->visRgn, ca.list);
	InsetRect(&r, -1, -1);
	FrameRect(&r);
}

static pascal Boolean
ca_filter(DialogPtr d, EventRecord *e, short *hit)
{
	Point p;
	char key;

	if (e->what == mouseDown) {
		p = e->where;
		SetPort(d);
		GlobalToLocal(&p);
		{
			Rect r = item_rect(CA_LIST);
			if (PtInRect(p, &r) && ca.list) {
				LClick(p, e->modifiers, ca.list);
				buttons();
				*hit = CA_LIST;
				return true;
			}
		}
	} else if (e->what == keyDown || e->what == autoKey) {
		key = e->message & charCodeMask;
		if (key == 0x1B || ((e->modifiers & cmdKey) && key == '.')) {
			*hit = CA_CANCEL;
			return true;
		}
		if (!(e->modifiers & cmdKey) && key != 13 && key != 3)
			ca.touched = true;
	}
	return ModalDialogFilter(d, e, hit);
}

/* the mask to suggest when adding: the selected person's */
static void
suggest_mask(char *out, size_t size)
{
	const char *nick = userlist_selected_nick();

	if (nick)
		snprintf(out, size, "%s!*@*", nick);
	else
		strlcpy(out, "*!*@", size);
}

static void
add_mask(void)
{
	char mask[96], prompt[80];
	short w = ca.which;

	suggest_mask(mask, sizeof(mask));
	snprintf(prompt, sizeof(prompt), "Add a %s (nick!user@host, * for "
	  "any part):", list_names[w]);
	if (!ask_text("Channel Admin", prompt, mask, sizeof(mask)) ||
	  mask[0] == '\0')
		return;
	SetPort(ca.dlg);
	irc_printf(ca.conn, "MODE %s +%c %s\r\n", ca.chan, list_modes[w], mask);
	if (ca.nmasks[w] < MAX_MASKS)
		strlcpy(ca.masks[w][ca.nmasks[w]++], mask, sizeof(ca.masks[w][0]));
	fill_list();
	buttons();
}

static void
remove_mask(void)
{
	short w = ca.which, row = selected_row();

	if (row < 0 || row >= ca.nmasks[w])
		return;
	irc_printf(ca.conn, "MODE %s -%c %s\r\n", ca.chan, list_modes[w],
	  ca.masks[w][row]);
	memmove(&ca.masks[w][row], &ca.masks[w][row + 1],
	  (ca.nmasks[w] - row - 1) * sizeof(ca.masks[w][0]));
	ca.nmasks[w]--;
	fill_list();
	buttons();
}

/* Save: sends what changed */
static void
save(struct irc_channel *channel)
{
	char topic[400], key[64], limit[12], plus[16], minus[16];
	short i, np = 0, nm = 0;
	bool on, was;

	get_text(CA_TOPIC, topic, sizeof(topic));
	if (channel && strcmp(topic, channel->topic) != 0)
		irc_printf(ca.conn, "TOPIC %s :%s\r\n", ca.chan, topic);

	for (i = 0; mode_letters[i]; i++) {
		on = get_check(CA_T + i);
		was = strchr(ca.modes, mode_letters[i]) != NULL;
		if (on && !was)
			plus[np++] = mode_letters[i];
		else if (!on && was)
			minus[nm++] = mode_letters[i];
	}
	plus[np] = minus[nm] = '\0';
	if (np || nm)
		irc_printf(ca.conn, "MODE %s %s%s%s%s\r\n", ca.chan,
		  np ? "+" : "", plus, nm ? "-" : "", minus);

	get_text(CA_KEY, key, sizeof(key));
	if (strcmp(key, ca.key) != 0) {
		if (ca.key[0])
			irc_printf(ca.conn, "MODE %s -k %s\r\n", ca.chan, ca.key);
		if (key[0])
			irc_printf(ca.conn, "MODE %s +k %s\r\n", ca.chan, key);
	}
	get_text(CA_LIMIT, limit, sizeof(limit));
	if (strcmp(limit, ca.limit) != 0) {
		if (limit[0] && atoi(limit) > 0)
			irc_printf(ca.conn, "MODE %s +l %d\r\n", ca.chan,
			  atoi(limit));
		else if (ca.limit[0])
			irc_printf(ca.conn, "MODE %s -l\r\n", ca.chan);
	}
}

/* splits a 324 reply's modes ("+tnkl key 10") into letters, key, limit */
static void
parse_modes(struct irc_msg *msg)
{
	const char *m = msg->arg[2];
	short argi = 3;

	ca.modes[0] = ca.key[0] = ca.limit[0] = '\0';
	strlcpy(ca.modes, m, sizeof(ca.modes));
	for (; *m; m++) {
		if (*m == 'k' && argi < IRC_MSG_MAX_ARGS)
			strlcpy(ca.key, msg->arg[argi++], sizeof(ca.key));
		else if (*m == 'l' && argi < IRC_MSG_MAX_ARGS)
			strlcpy(ca.limit, msg->arg[argi++], sizeof(ca.limit));
	}
	/* a trailing argument can land in the message text instead */
	if (strchr(ca.modes, 'l') && ca.limit[0] == '\0' && msg->msg[0])
		strlcpy(ca.limit, msg->msg, sizeof(ca.limit));
	else if (strchr(ca.modes, 'k') && ca.key[0] == '\0' && msg->msg[0])
		strlcpy(ca.key, msg->msg, sizeof(ca.key));
}

bool
chanadmin_numeric(struct irc_connection *conn, struct irc_msg *msg)
{
	short w = -1, end = -1;
	GrafPtr old_port;

	if (ca.dlg == NULL || conn != ca.conn ||
	  strcasecmp(msg->arg[1], ca.chan) != 0)
		return false;

	switch (msg->code) {
	case 324:		/* the channel's modes */
		parse_modes(msg);
		if (!ca.touched) {
			GetPort(&old_port);
			SetPort(ca.dlg);
			show_modes();
			SetPort(old_port);
		}
		return false;	/* irc.c notes them too */
	case 367: w = 0; break;		/* a ban */
	case 368: end = 0; break;
	case 348: w = 1; break;		/* an exception */
	case 349: end = 1; break;
	case 346: w = 2; break;		/* an invite exception */
	case 347: end = 2; break;
	default:
		return false;
	}
	if (end >= 0) {
		ca.loading[end] = false;
		return true;
	}
	if (!ca.loading[w]) {
		/* a fresh list */
		ca.loading[w] = true;
		ca.nmasks[w] = 0;
	}
	if (ca.nmasks[w] < MAX_MASKS)
		strlcpy(ca.masks[w][ca.nmasks[w]++], msg->arg[2],
		  sizeof(ca.masks[w][0]));
	if (w == ca.which) {
		GetPort(&old_port);
		SetPort(ca.dlg);
		fill_list();
		buttons();
		SetPort(old_port);
	}
	return true;			/* shown here, not in the server window */
}

void
chanadmin_show(void)
{
	struct chatter *c = inputline_target();
	struct chatter_tab *tab;
	struct irc_channel *channel;
	ModalFilterUPP filter;
	UserItemUPP draw;
	short hit, type, i;
	Handle h;
	Rect r, bounds;
	Point cell;
	GrafPtr old_port;
	char note[120];

	if (c == NULL || (tab = c->current_tab) == NULL ||
	  (channel = tab->channel) == NULL || tab->conn == NULL ||
	  tab->conn->state != IRC_STATE_CONNECTED) {
		warn("Bring a channel's window to the front first.");
		return;
	}

	memset(&ca, 0, sizeof(ca));
	ca.conn = tab->conn;
	strlcpy(ca.chan, channel->name, sizeof(ca.chan));
	/* until the server says: what MacIRC knows */
	for (i = 0; channel->mode[i] && channel->mode[i] != ' '; i++)
		;
	memcpy(ca.modes, channel->mode, i < 15 ? i : 15);

	GetPort(&old_port);
	ca.dlg = GetNewDialog(CA_DLOG, NULL, (WindowPtr)-1);
	if (ca.dlg == NULL)
		return;
	SetPort(ca.dlg);
	{
		Str255 title;
		snprintf(note, sizeof(note), "Channel Admin: %s", ca.chan);
		title[0] = strlen(note);
		memcpy(title + 1, note, title[0]);
		SetWTitle(ca.dlg, title);
	}

	draw = NewUserItemUPP(draw_list);
	GetDialogItem(ca.dlg, CA_LIST, &type, &h, &r);
	SetDialogItem(ca.dlg, CA_LIST, type, (Handle)draw, &r);
	r.right -= 15;
	SetRect(&bounds, 0, 0, 1, 0);
	cell.h = r.right - r.left;
	cell.v = ROW_H;
	TextFont(geneva);
	TextSize(9);
	ca.list = LNew(&r, &bounds, cell, 0, ca.dlg, true, false, false, true);
	if (ca.list)
		(**ca.list).selFlags = lOnlyOne;

	set_text(CA_TOPIC, channel->topic);
	show_modes();
	show_which(0);
	buttons();
	{
		/* are we an op here? */
		bool op = false;
		struct irc_channel_nick *n;
		for (n = &channel->nicks[channel->first_nick];
		  channel->nnicks && n; n = n->next_nick >= 0 ?
		  &channel->nicks[n->next_nick] : NULL)
			if (strcmp(n->nick, ca.conn->nick) == 0) {
				op = irc_nick_is_op(ca.conn, n->flags) ||
				  irc_nick_is_halfop(ca.conn, n->flags);
				break;
			}
		if (!op)
			set_text(CA_NOTE, "You aren't an operator here: the server "
			  "will refuse changes.");
	}

	irc_printf(ca.conn, "MODE %s\r\n", ca.chan);
	irc_printf(ca.conn, "MODE %s b\r\n", ca.chan);
	irc_printf(ca.conn, "MODE %s e\r\n", ca.chan);
	irc_printf(ca.conn, "MODE %s I\r\n", ca.chan);

	SetDialogDefaultItem(ca.dlg, CA_SAVE);
	SetDialogCancelItem(ca.dlg, CA_CANCEL);
	SelectDialogItemText(ca.dlg, CA_TOPIC, 0, 0);
	ShowWindow(ca.dlg);
	filter = NewModalFilterUPP(ca_filter);
	for (;;) {
		ModalDialog(filter, &hit);
		if (ca.conn->state != IRC_STATE_CONNECTED)
			break;			/* disconnected meanwhile */
		if (hit == CA_SAVE) {
			channel = irc_find_channel(ca.conn, ca.chan);
			save(channel);
			break;
		}
		if (hit == CA_CANCEL || hit == -1)
			break;
		if (hit >= CA_T && hit <= CA_S) {
			set_check(hit, !get_check(hit));
			ca.touched = true;
		} else if (hit >= CA_BANS && hit <= CA_INVITES)
			show_which(hit - CA_BANS);
		else if (hit == CA_ADD)
			add_mask();
		else if (hit == CA_REMOVE)
			remove_mask();
	}
	DisposeModalFilterUPP(filter);
	if (ca.list)
		LDispose(ca.list);
	DisposeDialog(ca.dlg);
	DisposeUserItemUPP(draw);
	ca.dlg = NULL;
	ca.list = NULL;
	SetPort(old_port);
}
