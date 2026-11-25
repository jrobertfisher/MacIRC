/*
 * MacIRC: TLS for IRC connections. See tls.h.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <stdio.h>
#include "tls.h"
#include "mbedtls/error.h"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"

/* RSA key exchange: the client encrypts one secret with the server's RSA
   key (small public exponent), which is quick even on a 68030 */
static const int rsa_suites[] = {
	MBEDTLS_TLS_RSA_WITH_AES_128_GCM_SHA256,
	MBEDTLS_TLS_RSA_WITH_AES_256_GCM_SHA384,
	MBEDTLS_TLS_RSA_WITH_AES_128_CBC_SHA256,
	MBEDTLS_TLS_RSA_WITH_AES_128_CBC_SHA,
	0
};

/* ECDHE: forward secrecy, but a minute or more of arithmetic on a 68030 */
static const int ecdhe_suites[] = {
	MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
	MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
	MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
	0
};

/* X25519 first (cheaper than P-256 in software), then P-256, the curve
   most servers offer */
static const uint16_t groups[] = {
	MBEDTLS_SSL_IANA_TLS_GROUP_X25519,
	MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1,
	MBEDTLS_SSL_IANA_TLS_GROUP_NONE
};

static int slow_cpu(void)
{
#if defined(__m68k__) || defined(__mc68000__)
	return 1;       /* even a 68040 takes many seconds for ECDHE */
#else
	return 0;
#endif
}

int
tls_begin(struct irc_tls *t, const char *host, int kx,
    mbedtls_ssl_send_t *send, mbedtls_ssl_recv_t *recv, void *io)
{
	static const char pers[] = "MacIRC TLS";
	int ret;

	memset(t, 0, sizeof(*t));
	mbedtls_ssl_init(&t->ssl);
	mbedtls_ssl_config_init(&t->conf);
	mbedtls_ctr_drbg_init(&t->drbg);
	mbedtls_entropy_init(&t->entropy);
	t->set_up = 1;

	if (kx == TLS_KX_AUTO)
		kx = slow_cpu() ? TLS_KX_RSA : TLS_KX_ECDHE;
	t->kx = kx;

	if ((ret = mbedtls_ctr_drbg_seed(&t->drbg, mbedtls_entropy_func,
	    &t->entropy, (const unsigned char *)pers, sizeof(pers) - 1)) != 0)
		return ret;
	if ((ret = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT,
	    MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) != 0)
		return ret;

	/* TLS 1.2: TLS 1.3 always uses (EC)DHE, too slow on a 68030 */
	mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
	mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
	/* no certificate store: the caller pins the certificate instead */
	mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_NONE);
	mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &t->drbg);
	mbedtls_ssl_conf_ciphersuites(&t->conf,
	    kx == TLS_KX_RSA ? rsa_suites : ecdhe_suites);
	mbedtls_ssl_conf_groups(&t->conf, groups);

	if ((ret = mbedtls_ssl_setup(&t->ssl, &t->conf)) != 0)
		return ret;
	if (host && host[0] &&
	    (ret = mbedtls_ssl_set_hostname(&t->ssl, host)) != 0)
		return ret;
	mbedtls_ssl_set_bio(&t->ssl, io, send, recv, NULL);
	return 0;
}

int
tls_step(struct irc_tls *t)
{
	int ret;

	if (t->done)
		return 1;
	if (mbedtls_ssl_is_handshake_over(&t->ssl)) {
		t->done = 1;
		return 1;
	}
	ret = mbedtls_ssl_handshake_step(&t->ssl);
	if (ret == 0) {
		if (mbedtls_ssl_is_handshake_over(&t->ssl)) {
			t->done = 1;
			return 1;
		}
		return 0;
	}
	if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE ||
	    ret == MBEDTLS_ERR_SSL_ASYNC_IN_PROGRESS ||
	    ret == MBEDTLS_ERR_SSL_CRYPTO_IN_PROGRESS)
		return 0;
	return ret;
}

int
tls_read(struct irc_tls *t, unsigned char *buf, size_t len)
{
	int ret = mbedtls_ssl_read(&t->ssl, buf, len);

	if (ret > 0)
		return ret;
	if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
		return 0;
	if (ret == 0 || ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
		return -1;              /* the server closed the connection */
	return ret;
}

int
tls_write(struct irc_tls *t, const unsigned char *buf, size_t len,
    void (*idle)(void))
{
	size_t done = 0;
	int ret;

	while (done < len) {
		ret = mbedtls_ssl_write(&t->ssl, buf + done, len - done);
		if (ret > 0) {
			done += ret;
			continue;
		}
		if (ret == MBEDTLS_ERR_SSL_WANT_WRITE || ret == MBEDTLS_ERR_SSL_WANT_READ) {
			if (idle)
				idle();
			continue;
		}
		return ret;
	}
	return (int)len;
}

void
tls_end(struct irc_tls *t, int notify)
{
	if (!t->set_up)
		return;
	if (notify && t->done)
		mbedtls_ssl_close_notify(&t->ssl);
	mbedtls_ssl_free(&t->ssl);
	mbedtls_ssl_config_free(&t->conf);
	mbedtls_ctr_drbg_free(&t->drbg);
	mbedtls_entropy_free(&t->entropy);
	t->set_up = 0;
	t->done = 0;
}

const char *
tls_cipher(struct irc_tls *t)
{
	const char *c = mbedtls_ssl_get_ciphersuite(&t->ssl);
	return c ? c : "?";
}

int
tls_fingerprint(struct irc_tls *t, unsigned char out[32])
{
	const mbedtls_x509_crt *crt = mbedtls_ssl_get_peer_cert(&t->ssl);

	if (crt == NULL)
		return -1;
	return mbedtls_sha256(crt->raw.p, crt->raw.len, out, 0);
}

void
tls_issuer(struct irc_tls *t, char *out, size_t len)
{
	const mbedtls_x509_crt *crt = mbedtls_ssl_get_peer_cert(&t->ssl);

	if (len == 0)
		return;
	out[0] = '\0';
	if (crt == NULL || mbedtls_x509_dn_gets(out, len, &crt->issuer) < 0)
		snprintf(out, len, "unknown issuer");
}

int
tls_server_gave_up(int err)
{
	return err == MBEDTLS_ERR_NET_RECV_FAILED ||
	    err == MBEDTLS_ERR_NET_SEND_FAILED ||
	    err == MBEDTLS_ERR_NET_CONN_RESET ||
	    err == MBEDTLS_ERR_SSL_CONN_EOF ||
	    err == MBEDTLS_ERR_SSL_TIMEOUT;
}

void
tls_error_text(int err, char *out, size_t len)
{
#if defined(MBEDTLS_ERROR_C)
	char t[100];
	mbedtls_strerror(err, t, sizeof(t));
	snprintf(out, len, "%s (-0x%04x)", t, (unsigned)-err);
#else
	snprintf(out, len, "TLS error -0x%04x", (unsigned)-err);
#endif
}
