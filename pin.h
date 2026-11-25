/*
 * MacIRC: certificate pinning ("trust on first use"), like SSH's known_hosts.
 *
 * The list of known servers is text, one line per server:
 *     host port sha256-hex issuer...
 * These functions work on that text; reading and writing the file is the
 * caller's job. Plain C, testable on any computer.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_PIN_H
#define MACIRC_PIN_H

#include <stddef.h>

enum {
	PIN_NEW = 0,            /* this server isn't in the list yet */
	PIN_MATCH,              /* same certificate as last time */
	PIN_CHANGED             /* a different certificate: warn the user */
};

/* The certificate's SHA-256 as 64 lowercase hex digits. */
void pin_hex(const unsigned char fp[32], char out[65]);

/* Looks host:port up in text (may be NULL). For PIN_CHANGED, the stored
   fingerprint and issuer are copied to old_fp / old_issuer if given. */
int pin_check(const char *text, const char *host, unsigned short port,
    const char *fp_hex, char *old_fp, size_t old_fp_len,
    char *old_issuer, size_t old_issuer_len);

/* Returns new text (from malloc) with host:port's line set to fp_hex and
   issuer, replacing any line it had. NULL if out of memory. */
char *pin_set(const char *text, const char *host, unsigned short port,
    const char *fp_hex, const char *issuer);

#endif
