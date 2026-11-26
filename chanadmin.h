/*
 * MacIRC: Admin > Channel Admin. See chanadmin.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_CHANADMIN_H
#define MACIRC_CHANADMIN_H

struct irc_connection;
struct irc_msg;

/* opens the window for the channel in front */
void chanadmin_show(void);

/* a numeric reply while it's open: true if it was for the window (and
   shouldn't be printed) */
bool chanadmin_numeric(struct irc_connection *conn, struct irc_msg *msg);

#endif
