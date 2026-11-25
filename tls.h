/*
 * MacIRC: TLS for IRC connections (port 6697), over mbedTLS.
 *
 * Plain C with no Mac calls: the network is reached only through the send
 * and receive functions the caller passes in (MacTCP on the Mac, sockets in
 * the tests on a modern computer). The handshake runs one step at a time, so
 * the Mac's event loop keeps running while it happens.
 *
 * Key exchange: on a slow Mac, RSA (one RSA public-key operation, a few
 * seconds even on a 68030); otherwise ECDHE on P-256 or X25519, for forward
 * secrecy. Certificates are not checked against roots: the caller pins them
 * (see pin.h) using tls_fingerprint().
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_TLS_H
#define MACIRC_TLS_H

#include <stddef.h>
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"   /* the MBEDTLS_ERR_NET_ codes (no sockets used) */

enum {
	TLS_KX_AUTO = 0,        /* RSA on a slow (68k) Mac, ECDHE elsewhere */
	TLS_KX_RSA,             /* RSA key exchange only: fast, no forward secrecy */
	TLS_KX_ECDHE            /* ECDHE only: forward secrecy, slow on 68k */
};

struct irc_tls {
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config conf;
	mbedtls_ctr_drbg_context drbg;
	mbedtls_entropy_context entropy;
	int set_up;
	int done;               /* handshake finished */
	int kx;                 /* TLS_KX_RSA or TLS_KX_ECDHE, as offered */
};

/* Starts a TLS session over the caller's connection. host is sent as SNI.
   Returns 0, or a negative mbedTLS error. */
int tls_begin(struct irc_tls *t, const char *host, int kx,
    mbedtls_ssl_send_t *send, mbedtls_ssl_recv_t *recv, void *io);

/* Advances the handshake. Returns 1 when it has finished, 0 while it is
   still going (call again later), or a negative mbedTLS error. */
int tls_step(struct irc_tls *t);

/* Decrypted bytes: returns how many, 0 if none have arrived yet, or a
   negative value when the connection has closed or failed. */
int tls_read(struct irc_tls *t, unsigned char *buf, size_t len);

/* Sends all of buf. Returns len, or a negative mbedTLS error. The caller's
   send function may ask to be called again (WANT_WRITE); idle(), if given,
   runs between tries. */
int tls_write(struct irc_tls *t, const unsigned char *buf, size_t len,
    void (*idle)(void));

/* Ends the session (sending close_notify if notify) and frees it. */
void tls_end(struct irc_tls *t, int notify);

/* After the handshake: the cipher suite's name, the SHA-256 of the
   server's certificate (returns 0 on success), and the certificate's
   issuer as text. */
const char *tls_cipher(struct irc_tls *t);
int tls_fingerprint(struct irc_tls *t, unsigned char out[32]);
void tls_issuer(struct irc_tls *t, char *out, size_t len);

/* True if err means the server dropped a slow handshake, so trying again
   with RSA key exchange may succeed. */
int tls_server_gave_up(int err);

/* A short description of an mbedTLS error. */
void tls_error_text(int err, char *out, size_t len);

#endif
