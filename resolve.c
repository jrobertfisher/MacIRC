/*
 * MacIRC: host name lookup, replacing Apple's MacTCP DNR glue (dnr.c), which
 * can't be redistributed. A dotted address needs no lookup; otherwise Open
 * Transport's own resolver is used (System 7.5 and later with Open
 * Transport). On a Mac with only MacTCP, connect by IP address.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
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
