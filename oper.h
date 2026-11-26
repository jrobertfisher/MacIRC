/*
 * MacIRC: Admin > Server Operator. See oper.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_OPER_H
#define MACIRC_OPER_H

struct irc_connection;
struct irc_msg;

/* opens the window for the front window's server */
void oper_show(void);

/* just connected: logs in as an operator if Remember and automatic
   login were ticked for this server */
void oper_autologin(struct irc_connection *conn);

/* a numeric reply: notes when we become an operator */
void oper_numeric(struct irc_connection *conn, struct irc_msg *msg);

#endif
