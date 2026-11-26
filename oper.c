/*
 * MacIRC: Admin > Server Operator, for IRC operators: log in (OPER), kill,
 * K-lines and G-lines, wallops, server notices and rehash, on the front
 * window's server. Replies show in the server window.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stdint.h"
#include "oper.h"
#include "chatter.h"
#include "irc.h"
#include "inputline.h"
#include "userlist.h"
#include "util.h"
#include "settings.h"
#include "secret.h"

#define OP_DLOG		145
enum {
	OP_CLOSE = 1, OP_STATUS, OP_NAME_LABEL, OP_NAME, OP_PASS_LABEL,
	OP_PASS, OP_LOGIN, OP_TARGET_LABEL, OP_TARGET, OP_REASON_LABEL,
	OP_REASON, OP_MINUTES_LABEL, OP_MINUTES, OP_MINUTES_NOTE,
	OP_KILL, OP_KLINE, OP_GLINE, OP_UNKLINE, OP_WALLOPS_LABEL,
	OP_WALLOPS, OP_SEND_WALLOPS, OP_SNOTICE, OP_REHASH, OP_REMEMBER,
	OP_AUTO
};

static DialogPtr op_dlg;
static struct irc_connection *op_conn;
static char op_password[32];
static char op_name[32];	/* remembered while MacIRC runs */

static Handle
item_handle(short n)
{
	short type;
	Handle h;
	Rect r;

	GetDialogItem(op_dlg, n, &type, &h, &r);
	return h;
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
status(void)
{
	char s[160];

	snprintf(s, sizeof(s), "%s on %s%s", op_conn->nick, op_conn->hostname,
	  op_conn->oper ? ": you are a server operator" :
	  ": not logged in as an operator");
	set_text(OP_STATUS, s);
}

void
oper_numeric(struct irc_connection *conn, struct irc_msg *msg)
{
	GrafPtr old_port;

	if (msg->code != 381)		/* RPL_YOUREOPER */
		return;
	conn->oper = true;
	if (op_dlg && conn == op_conn) {
		GetPort(&old_port);
		SetPort(op_dlg);
		status();
		SetPort(old_port);
	}
}

static pascal Boolean
op_filter(DialogPtr d, EventRecord *e, short *hit)
{
	char key;

	if (e->what == keyDown || e->what == autoKey) {
		key = e->message & charCodeMask;
		if (key == 0x1B || ((e->modifiers & cmdKey) && key == '.')) {
			*hit = OP_CLOSE;
			return true;
		}
		if (key == 13 || key == 3) {
			/* Return acts on the field being typed in */
			short f = ((DialogPeek)d)->editField + 1;
			*hit = f == OP_PASS || f == OP_NAME ? OP_LOGIN :
			  f == OP_WALLOPS ? OP_SEND_WALLOPS : 0;
			if (*hit != 0)
				return true;
			e->what = nullEvent;	/* not a line break */
			return false;
		}
	}
	return PasswordDialogFieldFilter(d, e, hit);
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

/* saves this server's login (Settings' file) */
static void
remember(bool autologin)
{
	struct oper_entry *e = settings_find_oper(op_conn->hostname, op_conn->port);
	short i;

	if (e == NULL) {
		for (i = 0; i < MAX_OPERS && settings.opers[i].host[0]; i++)
			;
		if (i == MAX_OPERS) {
			/* full: the oldest goes */
			memmove(&settings.opers[0], &settings.opers[1],
			  (MAX_OPERS - 1) * sizeof(settings.opers[0]));
			i = MAX_OPERS - 1;
		}
		e = &settings.opers[i];
		memset(e, 0, sizeof(*e));
		server_key(e->host, sizeof(e->host), op_conn->hostname,
		  op_conn->port);
	}
	if (strcmp(e->name, op_name) != 0 && e->name[0])
		secret_delete(SECRET_OPER, e->host, e->name);	/* renamed */
	strlcpy(e->name, op_name, sizeof(e->name));
	strlcpy(e->password, op_password, sizeof(e->password));
	e->autologin = autologin;
	settings_save(&settings);
}

static void
forget(void)
{
	struct oper_entry *e = settings_find_oper(op_conn->hostname, op_conn->port);

	if (e == NULL)
		return;
	secret_delete(SECRET_OPER, e->host, e->name);
	memset(e, 0, sizeof(*e));
	settings_save(&settings);
}

/* a K-line or G-line: [minutes] mask :reason */
static void
ban(const char *cmd, const char *target, const char *reason,
  const char *minutes)
{
	char mask[100];

	/* a bare nick isn't a mask: ban by its host instead */
	if (strchr(target, '@') == NULL)
		snprintf(mask, sizeof(mask), "*@%s", target);
	else
		strlcpy(mask, target, sizeof(mask));
	if (minutes[0] && atoi(minutes) > 0)
		irc_printf(op_conn, "%s %d %s :%s\r\n", cmd, atoi(minutes), mask,
		  reason[0] ? reason : "Banned");
	else
		irc_printf(op_conn, "%s %s :%s\r\n", cmd, mask,
		  reason[0] ? reason : "Banned");
}

void
oper_show(void)
{
	struct chatter *c = inputline_target();
	struct chatter_tab *tab;
	ModalFilterUPP filter;
	GrafPtr old_port;
	short hit;
	char target[100], reason[200], minutes[12], text[400];
	const char *nick;
	struct oper_entry *saved;

	if (c == NULL || (tab = c->current_tab) == NULL || tab->conn == NULL ||
	  tab->conn->state != IRC_STATE_CONNECTED) {
		warn("Bring a connected server's window to the front first.");
		return;
	}
	op_conn = tab->conn;

	GetPort(&old_port);
	op_dlg = GetNewDialog(OP_DLOG, NULL, (WindowPtr)-1);
	if (op_dlg == NULL)
		return;
	SetPort(op_dlg);
	status();
	saved = settings_find_oper(op_conn->hostname, op_conn->port);
	if (saved)
		strlcpy(op_name, saved->name, sizeof(op_name));
	set_text(OP_NAME, op_name[0] ? op_name : op_conn->nick);
	set_check(OP_REMEMBER, saved != NULL);
	set_check(OP_AUTO, saved && saved->autologin);
	HiliteControl((ControlHandle)item_handle(OP_AUTO), saved ? 0 : 255);
	if ((nick = userlist_selected_nick()))
		set_text(OP_TARGET, nick);
	/* as Settings > Servers asks for at connecting */
	SetControlValue((ControlHandle)item_handle(OP_SNOTICE),
	  settings.mode_snotice != 0);
	PasswordDialogFieldFilterSetup(OP_PASS, op_password,
	  sizeof(op_password));
	if (saved && settings_pw(saved->password)[0]) {
		/* the saved password, shown as bullets */
		char dots[sizeof(op_password)];
		size_t n = strlen(saved->password);
		strlcpy(op_password, saved->password, sizeof(op_password));
		memset(dots, '\xA5', n);
		dots[n] = '\0';
		set_text(OP_PASS, dots);
	}
	SelectDialogItemText(op_dlg, op_conn->oper ? OP_TARGET : OP_PASS, 0,
	  32767);
	ShowWindow(op_dlg);
	filter = NewModalFilterUPP(op_filter);
	for (;;) {
		ModalDialog(filter, &hit);
		if (op_conn->state != IRC_STATE_CONNECTED)
			break;
		if (hit == OP_CLOSE || hit == -1)
			break;
		get_text(OP_TARGET, target, sizeof(target));
		get_text(OP_REASON, reason, sizeof(reason));
		get_text(OP_MINUTES, minutes, sizeof(minutes));
		switch (hit) {
		case OP_LOGIN:
			get_text(OP_NAME, op_name, sizeof(op_name));
			if (op_name[0] && op_password[0]) {
				irc_printf(op_conn, "OPER %s %s\r\n", op_name,
				  op_password);
				if (get_check(OP_REMEMBER))
					remember(get_check(OP_AUTO));
			} else
				SysBeep(10);
			break;
		case OP_REMEMBER:
			set_check(OP_REMEMBER, !get_check(OP_REMEMBER));
			HiliteControl((ControlHandle)item_handle(OP_AUTO),
			  get_check(OP_REMEMBER) ? 0 : 255);
			if (!get_check(OP_REMEMBER)) {
				set_check(OP_AUTO, false);
				forget();
			} else if (op_name[0] && op_password[0])
				remember(get_check(OP_AUTO));
			break;
		case OP_AUTO:
			set_check(OP_AUTO, !get_check(OP_AUTO));
			if ((saved = settings_find_oper(op_conn->hostname, op_conn->port))) {
				saved->autologin = get_check(OP_AUTO);
				settings_save(&settings);
			}
			break;
		case OP_KILL:
			if (target[0] == '\0' || strchr(target, '@')) {
				SysBeep(10);	/* a nick, not a mask */
				break;
			}
			irc_printf(op_conn, "KILL %s :%s\r\n", target,
			  reason[0] ? reason : "Killed");
			break;
		case OP_KLINE:
		case OP_GLINE:
			if (target[0] == '\0') {
				SysBeep(10);
				break;
			}
			ban(hit == OP_KLINE ? "KLINE" : "GLINE", target, reason,
			  minutes);
			break;
		case OP_UNKLINE:
			if (target[0] == '\0') {
				SysBeep(10);
				break;
			}
			irc_printf(op_conn, "UNKLINE %s\r\n", target);
			break;
		case OP_SEND_WALLOPS:
			get_text(OP_WALLOPS, text, sizeof(text));
			if (text[0] == '\0') {
				SysBeep(10);
				break;
			}
			irc_printf(op_conn, "WALLOPS :%s\r\n", text);
			set_text(OP_WALLOPS, "");
			break;
		case OP_SNOTICE: {
			ControlHandle ch = (ControlHandle)item_handle(OP_SNOTICE);
			bool on = !GetControlValue(ch);
			SetControlValue(ch, on);
			irc_printf(op_conn, "MODE %s %cs\r\n", op_conn->nick,
			  on ? '+' : '-');
			break;
		}
		case OP_REHASH:
			irc_printf(op_conn, "REHASH\r\n");
			break;
		}
	}
	PasswordDialogFieldFinish();
	memset(op_password, 0, sizeof(op_password));
	DisposeModalFilterUPP(filter);
	DisposeDialog(op_dlg);
	op_dlg = NULL;
	SetPort(old_port);
}

void
oper_autologin(struct irc_connection *conn)
{
	struct oper_entry *e = settings_find_oper(conn->hostname, conn->port);

	if (e && e->autologin && e->name[0] && settings_pw(e->password)[0])
		irc_printf(conn, "OPER %s %s\r\n", e->name, e->password);
}
