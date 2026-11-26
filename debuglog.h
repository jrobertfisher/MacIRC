/*
 * MacIRC: the debug log, "debug.log" next to the application, written
 * while File > Settings > Interface's "Write a debug log" is on: what the
 * program does, and the lines sent to and from servers (passwords left
 * out).
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_DEBUGLOG_H
#define MACIRC_DEBUGLOG_H

#include <stddef.h>
#include "stdint.h"

void dlog(const char *fmt, ...);

/* a line to or from a server (to: true if sent), with any password in
   PASS or OPER hidden */
void dlog_irc(const char *host, bool to, const char *line, size_t len);

#endif
