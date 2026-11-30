/*
 * MacIRC: host name lookup, replacing Apple's MacTCP DNR glue (dnr.c), which
 * can't be redistributed. A dotted address needs no lookup; otherwise Open
 * Transport's own resolver is used (System 7.5 and later with Open
 * Transport). On a Mac with only MacTCP, connect by IP address.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <Events.h>
#include <Gestalt.h>
#include <OpenTransport.h>
#include <OpenTptInternet.h>
#include "tcp.h"

static Boolean have_ot(void)
{
	long resp;
	return Gestalt(gestaltOpenTpt, &resp) == noErr &&
	  (resp & gestaltOpenTptPresentMask) && (resp & gestaltOpenTptTCPPresentMask);
}

OSErr
DNSResolveName(char *name, unsigned long *ipAddress, void (*yielder)(void))
{
	InetSvcRef svc;
	InetHostInfo host;
	OSStatus err;
	unsigned long ip;

	(void)yielder;
	*ipAddress = 0;
	if ((ip = ip2long(name)) != 0) {
		*ipAddress = ip;
		return noErr;
	}
	if (!have_ot())
		return nameSyntaxErr;   /* MacTCP only: use an IP address */
	if (InitOpenTransport() != noErr)
		return nameSyntaxErr;
	svc = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
	if (svc == NULL) {
		CloseOpenTransport();
		return (OSErr)err;
	}
	OTSetSynchronous(svc);
	err = OTInetStringToAddress(svc, name, &host);
	OTCloseProvider(svc);
	CloseOpenTransport();
	if (err != noErr)
		return (OSErr)err;
	if (host.addrs[0] == 0)
		return noResultProc;
	*ipAddress = host.addrs[0];
	return noErr;
}

/*
 * MacIRC: the same lookup without holding the Mac. Open Transport's internet
 * services are opened and asked asynchronously, and DNSLookupPoll() is called
 * from the event loop until the answer is in. The notifier can run at
 * deferred task time, so it only writes into its own lookup record.
 */
#define DNS_LOOKUPS	4
#define DNS_TIMEOUT	(30 * 60L)	/* ticks */

struct dns_lookup {
	Boolean in_use;
	Boolean cancelled;	/* nobody wants it; freed once it's open */
	Boolean asked;		/* OTInetStringToAddress was called */
	volatile Boolean opened;	/* T_OPENCOMPLETE came */
	volatile Boolean done;		/* T_DNRSTRINGTOADDRCOMPLETE came */
	volatile OSStatus open_err, err;
	volatile InetSvcRef svc;
	InetHostInfo host;
	char name[256];
	unsigned long start;
};

static struct dns_lookup dns_lookups[DNS_LOOKUPS];
static short dns_ot_users;	/* lookups holding InitOpenTransport */

static pascal void
dns_notify(void *context, OTEventCode code, OTResult result, void *cookie)
{
	struct dns_lookup *l = (struct dns_lookup *)context;

	if (code == T_OPENCOMPLETE) {
		l->open_err = result;
		l->svc = result == kOTNoError ? (InetSvcRef)cookie : NULL;
		l->opened = true;
	} else if (code == T_DNRSTRINGTOADDRCOMPLETE) {
		l->err = result;
		l->done = true;
	}
}

static void
dns_free(struct dns_lookup *l)
{
	if (l->svc != NULL)
		OTCloseProvider(l->svc);
	l->svc = NULL;
	l->in_use = false;
	if (--dns_ot_users == 0)
		CloseOpenTransport();
}

/* frees cancelled lookups once Open Transport has finished opening them */
static void
dns_reap(void)
{
	short n;

	for (n = 0; n < DNS_LOOKUPS; n++)
		if (dns_lookups[n].in_use && dns_lookups[n].cancelled &&
		  dns_lookups[n].opened)
			dns_free(&dns_lookups[n]);
}

/* starts looking up `name`; NULL (and *err) if it can't */
struct dns_lookup *
DNSLookupStart(const char *name, OSErr *err)
{
	struct dns_lookup *l = NULL;
	OSStatus e;
	size_t len;
	short n;

	dns_reap();
	if (!have_ot()) {
		*err = nameSyntaxErr;	/* MacTCP only: use an IP address */
		return NULL;
	}
	for (n = 0; n < DNS_LOOKUPS && l == NULL; n++)
		if (!dns_lookups[n].in_use)
			l = &dns_lookups[n];
	if (l == NULL) {
		*err = memFullErr;
		return NULL;
	}
	if (dns_ot_users == 0 && InitOpenTransport() != noErr) {
		*err = nameSyntaxErr;
		return NULL;
	}
	dns_ot_users++;
	memset(l, 0, sizeof(*l));
	l->in_use = true;
	len = strlen(name);
	if (len > sizeof(l->name) - 1)
		len = sizeof(l->name) - 1;
	memcpy(l->name, name, len);
	l->name[len] = '\0';
	l->start = TickCount();
	e = OTAsyncOpenInternetServices(kDefaultInternetServicesPath, 0,
	  NewOTNotifyUPP(dns_notify), l);
	if (e != noErr) {
		dns_free(l);
		*err = (OSErr)e;
		return NULL;
	}
	return l;
}

/* 1: still looking. 0: found, *ipAddress is set. -1: failed, *err is set.
   After 0 or -1 the lookup is finished: don't use it again. */
short
DNSLookupPoll(struct dns_lookup *l, unsigned long *ipAddress, OSErr *err)
{
	OSStatus e;

	if (TickCount() - l->start > DNS_TIMEOUT) {
		*err = DNS_ERR_TIMEOUT;
		DNSLookupCancel(l);
		return -1;
	}
	if (!l->opened)
		return 1;
	if (l->open_err != noErr) {
		*err = (OSErr)l->open_err;
		dns_free(l);
		return -1;
	}
	if (!l->asked) {
		l->asked = true;
		OTSetAsynchronous(l->svc);
		e = OTInetStringToAddress(l->svc, l->name, &l->host);
		if (e != noErr) {
			*err = (OSErr)e;
			dns_free(l);
			return -1;
		}
		return 1;
	}
	if (!l->done)
		return 1;
	e = l->err;
	*ipAddress = l->host.addrs[0];
	dns_free(l);
	if (e != noErr) {
		*err = (OSErr)e;
		return -1;
	}
	if (*ipAddress == 0) {
		*err = noResultProc;
		return -1;
	}
	return 0;
}

/* stops a lookup; one that Open Transport is still opening is freed later */
void
DNSLookupCancel(struct dns_lookup *l)
{
	if (l->opened)
		dns_free(l);
	else
		l->cancelled = true;
}
