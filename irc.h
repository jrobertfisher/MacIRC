/*
 * Copyright (c) 2022 joshua stein <jcs@jcs.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
 
#ifndef __IRC_H__
#define __IRC_H__

#include "chatter.h"
#include "tcp.h"
#include "tls.h"
#include "util.h"
#include "lists.h"

enum {
	IRC_STATE_DISCONNECTED = 0,
	IRC_STATE_DEAD,
	IRC_STATE_RESOLVING,		/* MacIRC: looking up the server's address */
	IRC_STATE_CONNECTING,		/* MacIRC: TCP open in progress */
	IRC_STATE_TLS_HANDSHAKE,	/* MacIRC: TLS handshake in progress */
	IRC_STATE_UNREGISTERED,
	IRC_STATE_CONNECTED
};

#define IRC_MSG_MAX_ARGS 7
#define IRC_MAX_MSG_SIZE 512

struct irc_msg {
	short code;
	char cmd[16];
	char source[80];
	char msg[IRC_MAX_MSG_SIZE];
	char arg[IRC_MSG_MAX_ARGS][64];
};

struct irc_user {
	char nick[32];
	char username[32];
	char hostname[128];
};

struct irc_channel_nick {
	char nick[32];
	unsigned char flags;
	short next_nick;
};

struct irc_channel {
	SLIST_ENTRY(irc_channel) list;
	struct chatter *chatter;
	struct irc_connection *connection;
	struct irc_channel_nick *nicks;
	char *nicks_buf;
	size_t nicks_buf_len;
	size_t nicks_buf_size;
	size_t nnicks;
	size_t nicks_size;
	short first_nick;
	char name[64];
	char mode[10];
	char topic[400];
};
SLIST_HEAD(irc_channels_head, irc_channel);

struct irc_connection {
	SLIST_ENTRY(irc_connection) list;
	short state;
	struct chatter *chatter;
	char *hostname;
	short port;
	char *password;
	char *nick;
	short nick_len;
	char *ident;
	char *realname;
	char *channel_autojoin;
	char current_whois[member_size(struct irc_channel_nick, nick)];
	char reply_to[64];		/* MacIRC: the window a /whois or /ping came from */
	bool did_autojoin;
	bool tried_alt_nick;		/* MacIRC: Settings > User's alternate */
	unsigned long ctcp_times[4];	/* MacIRC: the last CTCP requests (floods) */
	bool hide_motd;
	bool show_stats;		/* MacIRC: /lusers asked for the stats */
	bool use_tls;			/* MacIRC: a secure connection */
	bool oper;			/* MacIRC: logged in as a server operator */
	/* MacIRC: what the server says it supports (numeric 005) */
	char prefix_modes[8];		/* channel ranks, highest first: "qaohv" */
	char prefix_chars[8];		/* their symbols: "~&@%+" */
	char chantypes[8];		/* channel name prefixes: "#&" */
	char chanmodes[64];		/* "A,B,C,D": which modes take arguments */
	/* MacIRC: lines waiting to be sent, so as not to flood the server */
#define IRC_SENDQ_MAX	64
	char *sendq[IRC_SENDQ_MAX];
	short sendq_len[IRC_SENDQ_MAX];
	short sendq_head, sendq_count;
	unsigned long send_clock;	/* ticks: when the last line "ends" */
	/* MacIRC: the notify list (Settings > Lists) */
	bool has_monitor;		/* the server does MONITOR (005) */
	short ison_pending;		/* our ISONs out: their replies are ours */
	unsigned long ison_next;	/* ticks: when to ask again */
	char notify_online[LISTS_LEN];	/* who's on, as last seen */
	/* MacIRC: logging in to an account as we connect (SASL) */
	short sasl_state;		/* SASL_ below */
#define SASL_NONE	0
#define SASL_CAP_LS	1		/* asked what the server can do */
#define SASL_CAP_REQ	2		/* asked for sasl */
#define SASL_AUTH	3		/* logging in */
#define SASL_DONE	4
	bool sasl_offered;		/* "sasl" was in the CAP LS reply */
	/* MacIRC: reconnecting after a drop */
	bool user_quit;			/* disconnected on purpose */
	bool sent_quit;		/* MacIRC: QUIT sent: no PARTs or second QUIT */
	short reconnects;		/* tries since the last success */
	unsigned long reconnect_at;	/* ticks, or 0 */
	/* MacIRC: connecting without holding the Mac */
	struct dns_lookup *dns;		/* name lookup in progress, or NULL */
	ip_addr ip;			/* the server's address */
	unsigned long connect_start;	/* ticks, when the TCP open began */
	struct irc_tls *tls;		/* MacIRC: TLS session (port 6697), or NULL */
	unsigned long tls_start;
	bool tls_waiting;		/* MacIRC: a certificate question waits for
					   Mac#IRC to be the front application */
	bool tls_told;		/* MacIRC: ...and the window and a note
					   said so */
	unsigned long tls_front_at;	/* MacIRC: when Mac#IRC was seen in front
					   while the question waited (0: not yet) */
	bool tls_raised;		/* MacIRC: its window was brought forward
					   for the question */
	struct irc_channels_head channels_list;
	short nchannels;
	TCPiopb rcv_pb, send_pb, close_pb;
	TCPStatusPB status_pb;
	StreamPtr stream;
	wdsEntry wds[2];
	char obuf[512];
	char ibuf[2048]; /* RFC2812 says max line will be 512 */
	char line[512];
	short ibuflen;
	short linelen;
	bool flushing_ibuf;
	/* docs say 4*MTU+1024, but MTU will probably be <1500 */
	unsigned char tcp_buf[(4 * 1500) + 2048];
};
SLIST_HEAD(irc_connections_head, irc_connection);
extern struct irc_connections_head irc_connections_list;

struct irc_connection * irc_connect(struct chatter *chatter,
  const char *server, const unsigned short port, const char *password,
  const char *nick, const char *ident, const char *realname,
  bool hide_motd, const char *channel, bool tls);
void irc_close_connection(struct irc_connection *conn);
void irc_dealloc_connection(struct irc_connection *conn);
void irc_process(struct irc_connection *conn);
void irc_abort(struct irc_connection *conn);
void irc_close(struct irc_connection *conn);
/* MacIRC: the farewell message when quitting MacIRC (blank: Settings') */
extern char irc_farewell[200];
/* MacIRC: File > Quit's farewell question; false if cancelled */
bool irc_ask_farewell(void);
void irc_quit_all(void);
/* MacIRC: sends a line to the server (with its \r\n) */
size_t irc_printf(struct irc_connection *conn, const char *format, ...);
struct irc_channel *irc_find_channel(struct irc_connection *conn,
  char *channame);
void irc_process_input(struct irc_connection *conn,
  struct irc_channel *channel, char *query_nick, char *input);
/* MacIRC: nick ranks in a channel (struct irc_channel_nick's flags: a bit
   for each of the server's prefixes, the highest rank the highest bit) */
char irc_nick_prefix(struct irc_connection *conn, short flags);
bool irc_nick_is_op(struct irc_connection *conn, short flags);
bool irc_nick_is_halfop(struct irc_connection *conn, short flags);
bool irc_nick_is_voice(struct irc_connection *conn, short flags);
/* MacIRC: the notify list changed (Settings > Lists) */
void irc_notify_changed(void);
/* MacIRC: is name a channel (by the server's channel types)? */
bool irc_is_channel(struct irc_connection *conn, const char *name);
void irc_part_channel(struct irc_connection *conn,
  struct irc_channel *channel);
  
#endif