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

int
pin_check(const char *text, const char *host, unsigned short port,
    const char *fp_hex, char *old_fp, size_t old_fp_len,
    char *old_issuer, size_t old_issuer_len)
{
	const char *line = text, *end;
	char h[256], fp[65], iss[256];
	unsigned long pt;

	if (text == NULL)
		return PIN_NEW;
	while (*line) {
		end = line;
		while (*end && *end != '\n' && *end != '\r')
			end++;
		if (split_line(line, end - line, h, sizeof(h), &pt, fp, iss, sizeof(iss)) &&
		    pt == port && same_host(h, host)) {
			if (strcmp(fp, fp_hex) == 0)
				return PIN_MATCH;
			if (old_fp)
				snprintf(old_fp, old_fp_len, "%s", fp);
			if (old_issuer)
				snprintf(old_issuer, old_issuer_len, "%s", iss);
			return PIN_CHANGED;
		}
		line = end;
		while (*line == '\n' || *line == '\r')
			line++;
	}
	return PIN_NEW;
}

char *
pin_set(const char *text, const char *host, unsigned short port,
    const char *fp_hex, const char *issuer)
{
	size_t tlen = text ? strlen(text) : 0;
	size_t cap = tlen + strlen(host) + strlen(issuer) + 100;
	char *out = malloc(cap), *o;
	const char *line = text, *end;
	char h[256], fp[65];
	unsigned long pt;

	if (out == NULL)
		return NULL;
	o = out;
	/* keep every other line */
	while (line && *line) {
		end = line;
		while (*end && *end != '\n' && *end != '\r')
			end++;
		if (!(split_line(line, end - line, h, sizeof(h), &pt, fp, NULL, 0) &&
		    pt == port && same_host(h, host)) && end > line) {
			memcpy(o, line, end - line);
			o += end - line;
			*o++ = '\n';
		}
		line = end;
		while (*line == '\n' || *line == '\r')
			line++;
	}
	o += snprintf(o, cap - (o - out), "%s %u %s %s\n", host, (unsigned)port,
	    fp_hex, issuer);
	*o = '\0';
	return out;
}
