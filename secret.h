/*
 * MacIRC: saved passwords, in the Keychain or an encrypted file. See
 * secret.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_SECRET_H
#define MACIRC_SECRET_H

#include <stddef.h>

/* which login a password is for */
#define SECRET_SERVER		'S'	/* a server's password (host) */
#define SECRET_OPER		'O'	/* an operator login (name@host) */
#define SECRET_SASL		'A'	/* an account login (account@host) */

/* where it is: the first byte of the password's field in the
   Preferences file (1 is the older scrambled form, in the field) */
#define SECRET_IN_KEYCHAIN	2
#define SECRET_IN_FILE		3

/* can passwords be encrypted here (a 68020 or later)? */
bool secret_can_encrypt(void);

/* is there a Keychain to use? */
bool secret_keychain_available(void);

/* keeps pw for a login, in the Keychain if use_keychain (and there is
   one), else in the encrypted file; returns where (SECRET_IN_...), or 0
   if it couldn't, and the caller keeps it scrambled instead */
char secret_put(char kind, const char *host, const char *account,
  const char *pw, bool use_keychain);

/* gets a login's password from where it is; false if it can't (a
   cancelled keychain dialog, say) */
bool secret_get(char where, char kind, const char *host,
  const char *account, char *pw, size_t size);

/* forgets a login's password */
void secret_delete(char kind, const char *host, const char *account);

#endif
