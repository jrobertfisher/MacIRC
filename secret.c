/*
 * MacIRC: where saved passwords are kept (server passwords, server
 * operator logins), so none is in the Preferences file itself:
 *
 *  - in the Mac OS Keychain, where there is one (Mac OS 8.6 and later), as
 *    generic passwords ("Mac#IRC server password" for a host, "MacIRC
 *    operator password" for name@host), behind the keychain's own password;
 *  - otherwise in "MacIRC Passwords", encrypted with AES-256-GCM under a
 *    random key in "MacIRC Key" (both in the Preferences folder). Someone
 *    with the Preferences file alone can't read them; someone with the
 *    whole folder could, as MacIRC has to be able to log in by itself.
 *
 * On a 68000 Mac (no mbedTLS there) the caller keeps them scrambled.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <stdio.h>
#include <string.h>
#include <Folders.h>
#include <Gestalt.h>
#include <Files.h>
#include <Script.h>
#include "stdint.h"
#include "secret.h"
#include "mbedtls/gcm.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"

/* Apple's 68k glue for the Keychain Manager (libKeychainLib): its Pascal
   entry points, named as MPW named them */
pascal OSStatus KCGETKEYCHAINMANAGERVERSION(UInt32 *version);
pascal OSStatus KCADDGENERICPASSWORD(StringPtr service, StringPtr account,
  UInt32 length, const void *data, void **item);
pascal OSStatus KCFINDGENERICPASSWORD(StringPtr service, StringPtr account,
  UInt32 max, void *data, UInt32 *length, void **item);
pascal OSStatus KCDELETEITEM(void *item);
pascal OSStatus KCRELEASEITEM(void **item);

#define KEY_FILE	"\pMac#IRC Key"
#define STORE_FILE	"\pMac#IRC Passwords"
#define STORE_MAGIC	'MIp2'	/* records with 64-byte passwords */
#define MAX_RECORDS	32
#define MAX_PW		64

struct record {
	char kind;
	char host[64];
	char account[32];
	unsigned char nonce[12];
	unsigned char tag[16];
	unsigned char len;
	unsigned char ct[MAX_PW];
};

static struct record records[MAX_RECORDS];
static short nrecords = -1;		/* -1: not read yet */
static unsigned char key[32];
static bool have_key;
static mbedtls_ctr_drbg_context drbg;
static mbedtls_entropy_context entropy;
static bool drbg_ready;

bool
secret_can_encrypt(void)
{
	long cpu;

	return Gestalt(gestaltProcessorType, &cpu) == noErr &&
	  cpu >= gestalt68020;
}

/* (util.h needs the whole Toolbox: these two on their own) */
static void
copy_str(char *dst, const char *src, size_t size)
{
	size_t n = strlen(src);

	if (n >= size)
		n = size - 1;
	memcpy(dst, src, n);
	dst[n] = '\0';
}

static bool
same_host(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) {
		char x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
		char y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (x != y)
			return false;
	}
	return *a == *b;
}

/* --- the Keychain ------------------------------------------------------ */

/* the logins known to have a Keychain item (found or added this time), so
   MacIRC only looks for ones that are there: looking can bring up the
   keychain's password dialog */
#define MAX_KNOWN	(MAX_RECORDS + 8)
static struct { char kind; char host[64]; char account[32]; }
    known[MAX_KNOWN];
static short nknown;

static short
known_index(char kind, const char *host, const char *account)
{
	short i;

	for (i = 0; i < nknown; i++)
		if (known[i].kind == kind && same_host(known[i].host, host) &&
		  strcmp(known[i].account, account ? account : "") == 0)
			return i;
	return -1;
}

static void
known_add(char kind, const char *host, const char *account)
{
	if (known_index(kind, host, account) >= 0 || nknown == MAX_KNOWN)
		return;
	known[nknown].kind = kind;
	copy_str(known[nknown].host, host, sizeof(known[0].host));
	copy_str(known[nknown].account, account ? account : "",
	  sizeof(known[0].account));
	nknown++;
}

static void
known_remove(char kind, const char *host, const char *account)
{
	short i = known_index(kind, host, account);

	if (i < 0)
		return;
	memmove(&known[i], &known[i + 1], (nknown - i - 1) * sizeof(known[0]));
	nknown--;
}

static void
pstr_from(Str255 out, const char *s)
{
	size_t n = strlen(s);

	if (n > 255)
		n = 255;
	out[0] = n;
	memcpy(out + 1, s, n);
}

static bool
keychain_available(void)
{
	static short known = -1;
	UInt32 version;
	long arch;

	if (known < 0) {
		/* it's PowerPC code: only on a PowerPC Mac */
		known = Gestalt(gestaltSysArchitecture, &arch) == noErr &&
		  arch == gestaltPowerPC &&
		  KCGETKEYCHAINMANAGERVERSION(&version) == noErr;
	}
	return known;
}

static void
keychain_names(char kind, const char *host, const char *account,
  Str255 service, Str255 acct)
{
	char a[128];

	pstr_from(service, kind == SECRET_SERVER ? "Mac#IRC server password" :
	  kind == SECRET_SASL ? "Mac#IRC account password" :
	  "Mac#IRC operator password");
	if (account && account[0])
		snprintf(a, sizeof(a), "%s@%s", account, host);
	else
		copy_str(a, host, sizeof(a));
	pstr_from(acct, a);
}

static bool
keychain_get(char kind, const char *host, const char *account, char *pw,
  size_t size)
{
	Str255 service, acct;
	UInt32 len = 0;

	keychain_names(kind, host, account, service, acct);
	if (KCFINDGENERICPASSWORD(service, acct, size - 1, pw, &len,
	  NULL) != noErr)
		return false;
	pw[len < size ? len : size - 1] = '\0';
	known_add(kind, host, account);
	return true;
}

static void
keychain_delete(char kind, const char *host, const char *account)
{
	Str255 service, acct;
	char buf[8];
	UInt32 len;
	void *item = NULL;

	if (known_index(kind, host, account) < 0)
		return;			/* none (see known) */
	known_remove(kind, host, account);
	keychain_names(kind, host, account, service, acct);
	if (KCFINDGENERICPASSWORD(service, acct, sizeof(buf), buf, &len,
	  &item) == noErr && item) {
		KCDELETEITEM(item);
		KCRELEASEITEM(&item);
	}
	memset(buf, 0, sizeof(buf));
}

static bool
keychain_put(char kind, const char *host, const char *account,
  const char *pw)
{
	Str255 service, acct;
	char old[MAX_PW + 1];

	/* unchanged: nothing to do */
	if (known_index(kind, host, account) >= 0 &&
	  keychain_get(kind, host, account, old, sizeof(old)) &&
	  strcmp(old, pw) == 0) {
		memset(old, 0, sizeof(old));
		return true;
	}
	memset(old, 0, sizeof(old));
	keychain_delete(kind, host, account);
	keychain_names(kind, host, account, service, acct);
	if (KCADDGENERICPASSWORD(service, acct, strlen(pw), pw, NULL) != noErr)
		return false;
	known_add(kind, host, account);
	return true;
}

/* --- the encrypted file ------------------------------------------------ */

static bool
prefs_spec(ConstStr255Param name, FSSpec *spec)
{
	short vref;
	long dirid;
	OSErr err;

	if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder,
	  &vref, &dirid) != noErr)
		return false;
	err = FSMakeFSSpec(vref, dirid, name, spec);
	return err == noErr || err == fnfErr;
}

static bool
random_bytes(unsigned char *out, size_t len)
{
	if (!drbg_ready) {
		mbedtls_ctr_drbg_init(&drbg);
		mbedtls_entropy_init(&entropy);
		if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
		  (const unsigned char *)"MacIRC secrets", 14) != 0)
			return false;
		drbg_ready = true;
	}
	return mbedtls_ctr_drbg_random(&drbg, out, len) == 0;
}

/* reads the key, or makes one */
static bool
load_key(void)
{
	FSSpec spec;
	short ref;
	long n;

	if (have_key)
		return true;
	if (!prefs_spec(KEY_FILE, &spec))
		return false;
	if (FSpOpenDF(&spec, fsRdPerm, &ref) == noErr) {
		n = sizeof(key);
		have_key = FSRead(ref, &n, key) == noErr && n == sizeof(key);
		FSClose(ref);
		return have_key;
	}
	if (!random_bytes(key, sizeof(key)))
		return false;
	FSpCreate(&spec, 'MIRC', 'MIky', smSystemScript);
	if (FSpOpenDF(&spec, fsWrPerm, &ref) != noErr)
		return false;
	n = sizeof(key);
	have_key = FSWrite(ref, &n, key) == noErr && n == sizeof(key);
	FSClose(ref);
	return have_key;
}

static void
load_store(void)
{
	FSSpec spec;
	short ref;
	long n, magic = 0, count = 0;

	if (nrecords >= 0)
		return;
	nrecords = 0;
	if (!prefs_spec(STORE_FILE, &spec) ||
	  FSpOpenDF(&spec, fsRdPerm, &ref) != noErr)
		return;
	n = 4;
	FSRead(ref, &n, &magic);
	n = 4;
	FSRead(ref, &n, &count);
	if (magic == STORE_MAGIC && count > 0 && count <= MAX_RECORDS) {
		n = count * sizeof(struct record);
		if (FSRead(ref, &n, records) == noErr &&
		  n == count * (long)sizeof(struct record))
			nrecords = count;
	}
	FSClose(ref);
}

static void
save_store(void)
{
	FSSpec spec;
	short ref;
	long n, magic = STORE_MAGIC, count = nrecords;

	if (!prefs_spec(STORE_FILE, &spec))
		return;
	FSpCreate(&spec, 'MIRC', 'MIpw', smSystemScript);
	if (FSpOpenDF(&spec, fsWrPerm, &ref) != noErr)
		return;
	n = 4;
	FSWrite(ref, &n, &magic);
	n = 4;
	FSWrite(ref, &n, &count);
	n = nrecords * sizeof(struct record);
	FSWrite(ref, &n, records);
	GetFPos(ref, &n);
	SetEOF(ref, n);
	FSClose(ref);
}

static struct record *
find_record(char kind, const char *host, const char *account)
{
	short i;

	load_store();
	for (i = 0; i < nrecords; i++)
		if (records[i].kind == kind &&
		  same_host(records[i].host, host) &&
		  strcmp(records[i].account, account ? account : "") == 0)
			return &records[i];
	return NULL;
}

/* what's authenticated with each password: which login it's for, so a
   record can't be moved to another */
static size_t
record_aad(const struct record *r, unsigned char *aad)
{
	size_t n = 0, l;

	aad[n++] = r->kind;
	l = strlen(r->host);
	memcpy(aad + n, r->host, l);
	n += l;
	aad[n++] = 0;
	l = strlen(r->account);
	memcpy(aad + n, r->account, l);
	n += l;
	return n;
}

static bool
file_put(char kind, const char *host, const char *account, const char *pw)
{
	struct record *r;
	mbedtls_gcm_context gcm;
	unsigned char aad[128];
	size_t len = strlen(pw);
	bool ok;

	if (len > MAX_PW || !load_key())
		return false;
	r = find_record(kind, host, account);
	if (r == NULL) {
		if (nrecords == MAX_RECORDS) {
			memmove(&records[0], &records[1],
			  (MAX_RECORDS - 1) * sizeof(records[0]));
			nrecords--;
		}
		r = &records[nrecords++];
		memset(r, 0, sizeof(*r));
		r->kind = kind;
		copy_str(r->host, host, sizeof(r->host));
		copy_str(r->account, account ? account : "", sizeof(r->account));
	}
	if (!random_bytes(r->nonce, sizeof(r->nonce)))
		return false;
	r->len = len;
	mbedtls_gcm_init(&gcm);
	ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
	  mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, r->nonce,
	  sizeof(r->nonce), aad, record_aad(r, aad),
	  (const unsigned char *)pw, r->ct, sizeof(r->tag), r->tag) == 0;
	mbedtls_gcm_free(&gcm);
	if (ok)
		save_store();
	return ok;
}

static bool
file_get(char kind, const char *host, const char *account, char *pw,
  size_t size)
{
	struct record *r = find_record(kind, host, account);
	mbedtls_gcm_context gcm;
	unsigned char aad[128];
	bool ok;

	if (r == NULL || r->len >= size || !load_key())
		return false;
	mbedtls_gcm_init(&gcm);
	ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
	  mbedtls_gcm_auth_decrypt(&gcm, r->len, r->nonce, sizeof(r->nonce),
	  aad, record_aad(r, aad), r->tag, sizeof(r->tag), r->ct,
	  (unsigned char *)pw) == 0;
	mbedtls_gcm_free(&gcm);
	pw[ok ? r->len : 0] = '\0';
	return ok;
}

static void
file_delete(char kind, const char *host, const char *account)
{
	struct record *r = find_record(kind, host, account);

	if (r == NULL)
		return;
	memmove(r, r + 1, (char *)&records[nrecords] - (char *)(r + 1));
	nrecords--;
	save_store();
}

/* --- the interface ----------------------------------------------------- */

bool
secret_keychain_available(void)
{
	return secret_can_encrypt() && keychain_available();
}

char
secret_put(char kind, const char *host, const char *account,
  const char *pw, bool use_keychain)
{
	if (!secret_can_encrypt())
		return 0;
	if (use_keychain && keychain_available() &&
	  keychain_put(kind, host, account, pw)) {
		file_delete(kind, host, account);	/* moved to the Keychain */
		return SECRET_IN_KEYCHAIN;
	}
	if (file_put(kind, host, account, pw)) {
		if (keychain_available())
			keychain_delete(kind, host, account);	/* moved out */
		return SECRET_IN_FILE;
	}
	return 0;
}

bool
secret_get(char where, char kind, const char *host, const char *account,
  char *pw, size_t size)
{
	pw[0] = '\0';
	if (!secret_can_encrypt())
		return false;
	if (where == SECRET_IN_KEYCHAIN)
		return keychain_available() &&
		  keychain_get(kind, host, account, pw, size);
	if (where == SECRET_IN_FILE)
		return file_get(kind, host, account, pw, size);
	return false;
}

void
secret_delete(char kind, const char *host, const char *account)
{
	if (!secret_can_encrypt())
		return;
	if (keychain_available())
		keychain_delete(kind, host, account);
	file_delete(kind, host, account);
}
