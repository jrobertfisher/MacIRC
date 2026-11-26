/*
 * MacIRC: the debug log, "debug.log" next to the application, in a debug
 * build (cmake -DMACIRC_DEBUG=ON): what the program does, and the lines
 * sent to and from servers (passwords left out). Nothing otherwise.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_DEBUGLOG_H
#define MACIRC_DEBUGLOG_H

#include <stddef.h>
#include "stdint.h"

#ifdef MACIRC_DEBUG
void dlog(const char *fmt, ...);

/* a line to or from a server (to: true if sent), with any password in
   PASS or OPER hidden */
void dlog_irc(const char *host, bool to, const char *line, size_t len);
#else
#define dlog(...)	((void)0)
#define dlog_irc(...)	((void)0)
#endif

#endif
