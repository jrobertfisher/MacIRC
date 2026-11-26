/*
 * MacIRC: remembers where windows were (position and size), in "MacIRC
 * Window Positions" in the Preferences folder. Windows are known by a key:
 * "console", "users", "dcc", "input", or a channel or nick ("#mac").
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <Folders.h>
#include "stdint.h"
#include "winpos.h"
#include "util.h"

#define MAX_POS		48
#define POS_MAGIC	'MIwp'
#define POS_FILE	"\pMac#IRC Window Positions"

struct pos {
	char key[40];
	Rect r;		/* the content area, in screen coordinates */
};

static struct pos table[MAX_POS];
static short npos;

static bool
pos_file(FSSpec *spec)
{
	short vref;
	long dirid;
	OSErr err;

	if (FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder,
	  &vref, &dirid) != noErr)
		return false;
	err = FSMakeFSSpec(vref, dirid, POS_FILE, spec);
	return err == noErr || err == fnfErr;
}

void
winpos_load(void)
{
	FSSpec spec;
	short ref;
	long n, magic = 0, count = 0;

	npos = 0;
	if (!pos_file(&spec) || FSpOpenDF(&spec, fsRdPerm, &ref) != noErr)
		return;
	n = 4;
	FSRead(ref, &n, &magic);
	n = 4;
	FSRead(ref, &n, &count);
	if (magic == POS_MAGIC && count > 0 && count <= MAX_POS) {
		n = count * sizeof(struct pos);
		if (FSRead(ref, &n, table) == noErr && n == count *
		    (long)sizeof(struct pos))
			npos = count;
	}
	FSClose(ref);
}

void
winpos_save(void)
{
	FSSpec spec;
	short ref;
	long n, magic = POS_MAGIC, count = npos;

	if (!pos_file(&spec))
		return;
	FSpCreate(&spec, 'MIRC', 'MIwp', smSystemScript);	/* if new */
	if (FSpOpenDF(&spec, fsWrPerm, &ref) != noErr)
		return;
	n = 4;
	FSWrite(ref, &n, &magic);
	n = 4;
	FSWrite(ref, &n, &count);
	n = npos * sizeof(struct pos);
	FSWrite(ref, &n, table);
	GetFPos(ref, &n);
	SetEOF(ref, n);
	FSClose(ref);
}

static struct pos *
find(const char *key)
{
	short i;

	for (i = 0; i < npos; i++)
		if (strcasecmp(table[i].key, key) == 0)
			return &table[i];
	return NULL;
}

/* is r somewhere sensible: its title bar on a screen, not too small? */
static bool
usable(const Rect *r)
{
	Point p;

	if (r->right - r->left < 80 || r->bottom - r->top < 30)
		return false;
	p.h = r->left + 30;
	p.v = r->top - 8;		/* in the title bar */
	return PtInRgn(p, GetGrayRgn());
}

bool
winpos_get(const char *key, Rect *r)
{
	struct pos *p = find(key);

	if (p == NULL || !usable(&p->r))
		return false;
	*r = p->r;
	return true;
}

void
winpos_remember(const char *key, WindowPtr w)
{
	struct pos *p;
	Rect r;

	if (w == NULL || key == NULL || key[0] == '\0' ||
	    !((WindowPeek)w)->visible)
		return;
	r = (**((WindowPeek)w)->contRgn).rgnBBox;
	p = find(key);
	if (p == NULL) {
		if (npos == MAX_POS) {
			/* forget the oldest channel */
			memmove(&table[0], &table[1],
			  (MAX_POS - 1) * sizeof(struct pos));
			npos--;
		}
		p = &table[npos++];
		strlcpy(p->key, key, sizeof(p->key));
	}
	p->r = r;
}
