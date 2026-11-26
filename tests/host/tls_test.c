/*
 * Tests MacIRC's tls.c and pin.c natively, against a TLS IRC server on
 * 127.0.0.1:6697 with a certificate issued to "test.server" and a channel
 * #mac (ngIRCd, for one). Exits 0 if everything passed.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "tls.h"
#include "pin.h"

static int failures;
#define CHECK(cond, ...) do { if (cond) printf("ok    "); else { printf("FAIL  "); failures++; } \
	printf(__VA_ARGS__); printf("\n"); } while (0)

/* non-blocking socket I/O, as MacTCP polling is on the Mac */
static int sock_send(void *ctx, const unsigned char *b, size_t n)
{
	int r = send(*(int *)ctx, b, n, 0);
	if (r < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_NET_SEND_FAILED;
	return r;
}
static int sock_recv(void *ctx, unsigned char *b, size_t n)
{
	int r = recv(*(int *)ctx, b, n, 0);
	if (r < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_NET_RECV_FAILED;
	if (r == 0) return MBEDTLS_ERR_SSL_CONN_EOF;
	return r;
}
static void idle(void) { usleep(1000); }

static int connect_to(int port)
{
	struct sockaddr_in a = { 0 };
	int s = socket(AF_INET, SOCK_STREAM, 0);
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (connect(s, (struct sockaddr *)&a, sizeof(a)) != 0) { perror("connect"); exit(2); }
	fcntl(s, F_SETFL, O_NONBLOCK);
	return s;
}

/* one IRC session over TLS with the given key exchange */
static void session(int kx, const char *want_kx, unsigned char fp_out[32], char *issuer, size_t ilen)
{
	struct irc_tls t;
	int s = connect_to(6697), r, steps = 0, got = 0;
	char buf[2048], line[600], err[160];
	size_t n = 0;

	r = tls_begin(&t, "test.server", kx, sock_send, sock_recv, &s);
	CHECK(r == 0, "tls_begin (%s)", want_kx);
	while ((r = tls_step(&t)) == 0 && steps < 200000) { steps++; idle(); }
	if (r < 0) tls_error_text(r, err, sizeof(err)); else err[0] = 0;
	CHECK(r == 1, "handshake finishes step by step (%d steps) %s", steps, err);
	CHECK(strstr(tls_cipher(&t), want_kx) != NULL, "cipher %s uses %s key exchange", tls_cipher(&t), want_kx);
	CHECK(tls_fingerprint(&t, fp_out) == 0, "server certificate fingerprint");
	tls_issuer(&t, issuer, ilen);
	CHECK(strstr(issuer, "test.server") != NULL, "issuer: %s", issuer);

	snprintf(line, sizeof(line), "NICK tlstest\r\nUSER t 0 * :t\r\nJOIN #mac\r\n");
	CHECK(tls_write(&t, (unsigned char *)line, strlen(line), idle) == (int)strlen(line), "send NICK/USER/JOIN");
	for (steps = 0; steps < 5000 && !strstr(buf, " 366 tlstest #mac "); steps++) {
		r = tls_read(&t, (unsigned char *)buf + n, sizeof(buf) - 1 - n);
		if (r < 0) break;
		n += r; buf[n] = 0; got += r;
		idle();
	}
	CHECK(strstr(buf, " 001 tlstest ") != NULL, "registered (001 welcome)");
	CHECK(strstr(buf, " 366 tlstest #mac ") != NULL, "joined #mac over TLS (end of its names list)");
	tls_write(&t, (unsigned char *)"QUIT\r\n", 6, idle);
	tls_end(&t, 1);
	close(s);
}

int main(void)
{
	unsigned char fp1[32], fp2[32];
	char hex[65], other[65], issuer[256], old_fp[65], old_iss[256];
	char *list, *list2;

	session(TLS_KX_RSA, "TLS-RSA-WITH", fp1, issuer, sizeof(issuer));
	session(TLS_KX_ECDHE, "ECDHE-RSA", fp2, issuer, sizeof(issuer));
	CHECK(memcmp(fp1, fp2, 32) == 0, "same certificate both times");

	/* pinning */
	pin_hex(fp1, hex);
	CHECK(strlen(hex) == 64, "fingerprint as hex: %.16s...", hex);
	CHECK(pin_check(NULL, "test.server", 6697, hex, NULL, 0, NULL, 0) == PIN_NEW, "unknown server: new");
	list = pin_set(NULL, "test.server", 6697, hex, issuer);
	CHECK(list && pin_check(list, "TEST.server", 6697, hex, NULL, 0, NULL, 0) == PIN_MATCH, "pinned: match (host case ignored)");
	CHECK(pin_check(list, "test.server", 6698, hex, NULL, 0, NULL, 0) == PIN_NEW, "other port: new");
	memset(other, 'a', 64); other[64] = 0;
	CHECK(pin_check(list, "test.server", 6697, other, old_fp, sizeof(old_fp), old_iss, sizeof(old_iss)) == PIN_CHANGED &&
	      strcmp(old_fp, hex) == 0 && strcmp(old_iss, issuer) == 0, "different certificate: changed, old one reported");
	list2 = pin_set(list, "irc.example", 6697, other, "CN=Other CA");
	free(list);
	list = pin_set(list2, "test.server", 6697, other, "CN=Renewed");
	free(list2);
	CHECK(pin_check(list, "test.server", 6697, other, NULL, 0, NULL, 0) == PIN_MATCH &&
	      pin_check(list, "irc.example", 6697, other, NULL, 0, NULL, 0) == PIN_MATCH,
	      "adding to one server keeps the others");
	CHECK(pin_check(list, "test.server", 6697, hex, NULL, 0, NULL, 0) == PIN_MATCH,
	      "both of a server's certificates are trusted (several servers behind one name)");
	{
		/* up to PIN_KEEP per server, the oldest going first */
		char fps[PIN_KEEP + 2][65];
		int i, n = 0;
		const char *q;
		for (i = 0; i < PIN_KEEP + 2; i++) {
			memset(fps[i], 'b', 64);
			fps[i][0] = '0' + i;
			fps[i][64] = 0;
			list2 = pin_set(list, "many.example", 6697, fps[i], "CN=CA");
			free(list);
			list = list2;
		}
		for (q = list; (q = strstr(q, "many.example")) != NULL; q++)
			n++;
		CHECK(n == PIN_KEEP, "at most %d kept for one server (%d)", PIN_KEEP, n);
		CHECK(pin_check(list, "many.example", 6697, fps[0], NULL, 0, NULL, 0) == PIN_CHANGED &&
		      pin_check(list, "many.example", 6697, fps[PIN_KEEP + 1], NULL, 0, NULL, 0) == PIN_MATCH,
		      "the oldest went, the newest is kept");
		list2 = pin_set(list, "many.example", 6697, fps[PIN_KEEP + 1], "CN=CA");
		free(list);
		list = list2;
		n = 0;
		for (q = list; (q = strstr(q, fps[PIN_KEEP + 1])) != NULL; q++)
			n++;
		CHECK(n == 1, "the same certificate isn't kept twice");
	}
	CHECK(pin_check("# comment\n\ngarbage line\nshort 1 abc\n", "short", 1, "abc", NULL, 0, NULL, 0) == PIN_NEW,
	      "comments and malformed lines are ignored");
	printf("%s", list);
	free(list);

	printf("\n%s\n", failures ? "SOME TESTS FAILED" : "all passed");
	return failures != 0;
}
