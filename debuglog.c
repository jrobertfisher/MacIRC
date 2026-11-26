/*
 * MacIRC: the debug log. See debuglog.h.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifdef MACIRC_DEBUG
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "stdint.h"
#include "debuglog.h"
#include "util.h"

#define LOG_FILE	"debug.log"	/* next to the application */

void
dlog(const char *fmt, ...)
{
	FILE *f;
	va_list ap;

	if ((f = fopen(LOG_FILE, "a")) == NULL)
		return;
	fprintf(f, "%lu ", (unsigned long)TickCount());
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fclose(f);
}

void
dlog_irc(const char *host, bool to, const char *line, size_t len)
{
	char buf[520];
	size_t keep;

	while (len && (line[len - 1] == '\r' || line[len - 1] == '\n'))
		len--;
	if (len >= sizeof(buf))
		len = sizeof(buf) - 1;
	memcpy(buf, line, len);
	buf[len] = '\0';
	/* PASS <password>, OPER <name> <password>, and AUTHENTICATE's
	   login (base64, but readable all the same): not the passwords */
	if (to && strncasecmp(buf, "AUTHENTICATE ", 13) == 0 &&
	  strcmp(buf + 13, "PLAIN") != 0 && strcmp(buf + 13, "+") != 0 &&
	  strcmp(buf + 13, "*") != 0)
		strlcpy(buf + 13, "(hidden)", sizeof(buf) - 13);
	else if (to && strncasecmp(buf, "PASS ", 5) == 0)
		strlcpy(buf + 5, "(hidden)", sizeof(buf) - 5);
	else if (to && strncasecmp(buf, "OPER ", 5) == 0) {
		char *sp = strchr(buf + 5, ' ');
		keep = sp ? (size_t)(sp - buf) + 1 : len;
		strlcpy(buf + keep, "(hidden)", sizeof(buf) - keep);
	}
	dlog("%s %s %s", host, to ? "->" : "<-", buf);
}
#endif
