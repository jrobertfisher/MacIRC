/*
 * MacIRC: certificate pinning. See pin.h.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "pin.h"

void
pin_hex(const unsigned char fp[32], char out[65])
{
	static const char hx[] = "0123456789abcdef";
	int i;

	for (i = 0; i < 32; i++) {
		out[i * 2] = hx[fp[i] >> 4];
		out[i * 2 + 1] = hx[fp[i] & 15];
	}
	out[64] = '\0';
}

/* the line's fields: host, port, fingerprint, issuer (rest of the line).
   Returns 1 if the line has at least the first three. */
static int
split_line(const char *line, size_t len, char *host, size_t host_len,
    unsigned long *port, char *fp, char *issuer, size_t issuer_len)
{
	char buf[512];
	char *p, *h, *pt, *f;

	if (len >= sizeof(buf))
		len = sizeof(buf) - 1;
	memcpy(buf, line, len);
	buf[len] = '\0';
	p = buf;
	while (*p == ' ' || *p == '\t')
		p++;
	if (*p == '#' || *p == '\0')
		return 0;
	h = p;
	while (*p && *p != ' ' && *p != '\t') p++;
	if (!*p) return 0;
	*p++ = '\0';
	while (*p == ' ' || *p == '\t') p++;
	pt = p;
	while (*p && *p != ' ' && *p != '\t') p++;
	if (!*p) return 0;
	*p++ = '\0';
	while (*p == ' ' || *p == '\t') p++;
	f = p;
	while (*p && *p != ' ' && *p != '\t') p++;
	if (*p)
		*p++ = '\0';
	while (*p == ' ' || *p == '\t') p++;
	if (strlen(f) != 64)
		return 0;

	snprintf(host, host_len, "%s", h);
	*port = strtoul(pt, NULL, 10);
	memcpy(fp, f, 65);
	if (issuer)
		snprintf(issuer, issuer_len, "%s", p);
	return 1;
}

static int
same_host(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return *a == *b;
}

/* is this line host:port's? (its fingerprint and issuer into fp, iss) */
static int
line_is(const char *line, const char *end, const char *host,
    unsigned short port, char *fp, char *iss, size_t iss_len)
{
	char h[256];
	unsigned long pt;

	return split_line(line, end - line, h, sizeof(h), &pt, fp, iss,
	    iss_len) && pt == port && same_host(h, host);
}

/* the end of the line at line, and the start of the next */
static const char *
line_end(const char *line, const char **next)
{
	const char *end = line;

	while (*end && *end != '\n' && *end != '\r')
		end++;
	*next = end;
	while (**next == '\n' || **next == '\r')
		(*next)++;
	return end;
}

int
pin_check(const char *text, const char *host, unsigned short port,
    const char *fp_hex, char *old_fp, size_t old_fp_len,
    char *old_issuer, size_t old_issuer_len)
{
	const char *line = text, *end, *next;
	char fp[65], iss[256];
	int known = 0;

	if (text == NULL)
		return PIN_NEW;
	for (; *line; line = next) {
		end = line_end(line, &next);
		if (!line_is(line, end, host, port, fp, iss, sizeof(iss)))
			continue;
		if (strcmp(fp, fp_hex) == 0)
			return PIN_MATCH;
		/* known, with another certificate: the newest is reported */
		known = 1;
		if (old_fp)
			snprintf(old_fp, old_fp_len, "%s", fp);
		if (old_issuer)
			snprintf(old_issuer, old_issuer_len, "%s", iss);
	}
	return known ? PIN_CHANGED : PIN_NEW;
}

char *
pin_set(const char *text, const char *host, unsigned short port,
    const char *fp_hex, const char *issuer)
{
	size_t tlen = text ? strlen(text) : 0;
	size_t cap = tlen + strlen(host) + strlen(issuer) + 100;
	char *out = malloc(cap), *o;
	const char *line, *end, *next;
	char fp[65];
	int have = 0, skip;

	if (out == NULL)
		return NULL;
	/* how many host:port has already (besides this one) */
	for (line = text; line && *line; line = next) {
		end = line_end(line, &next);
		if (line_is(line, end, host, port, fp, NULL, 0) &&
		    strcmp(fp, fp_hex) != 0)
			have++;
	}
	/* the oldest go, to keep PIN_KEEP with the new one */
	skip = have >= PIN_KEEP ? have - (PIN_KEEP - 1) : 0;
	o = out;
	for (line = text; line && *line; line = next) {
		end = line_end(line, &next);
		if (end == line)
			continue;
		if (line_is(line, end, host, port, fp, NULL, 0)) {
			if (strcmp(fp, fp_hex) == 0)
				continue;	/* added again, as the newest */
			if (skip > 0) {
				skip--;
				continue;
			}
		}
		memcpy(o, line, end - line);
		o += end - line;
		*o++ = '\n';
	}
	o += snprintf(o, cap - (o - out), "%s %u %s %s\n", host, (unsigned)port,
	    fp_hex, issuer);
	*o = '\0';
	return out;
}
