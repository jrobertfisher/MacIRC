/*
 * MacIRC: DCC (direct client-to-client) file transfers and chats, and the
 * DCC Transfers window.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_DCC_H
#define MACIRC_DCC_H

#include "irc.h"

void dcc_init(void);

/* shows the DCC Transfers window */
void dcc_show(void);

/* a CTCP "DCC ..." request from nick (body without the \1s); true if it
   was a DCC request */
bool dcc_ctcp(struct irc_connection *conn, const char *nick, char *body);

/* /dcc send <nick> [file] | chat <nick> | get | close: args after "/dcc" */
void dcc_command(struct irc_connection *conn, char *args);

/* a line typed in a DCC chat window ("=nick"); true if sent */
bool dcc_chat_say(struct irc_connection *conn, const char *tabnick,
  const char *text);

/* closes everything (quitting) */
void dcc_atexit(void);

#endif
