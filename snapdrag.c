/*
 * MacIRC: dragging a window by its title bar, with magnetic edges. As the
 * gray outline nears another window's edge or the screen's edge, it snaps
 * to it: side by side (touching) or lined up (same left, top, ...). Hold
 * Option while dragging to place a window freely.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <LowMem.h>
#include "stdint.h"
#include "snapdrag.h"

#define SNAP		8	/* how near an edge pulls, in pixels */
#define MAX_OTHERS	32

static Rect others[MAX_OTHERS];
static short nothers;

static bool
option_down(void)
{
	KeyMap keys;

	GetKeys(keys);
	return (((unsigned char *)keys)[0x3A >> 3] >> (0x3A & 7)) & 1;
}

/* does [a1,a2] come within SNAP of [b1,b2]? */
static bool
near_range(short a1, short a2, short b1, short b2)
{
	return a1 <= b2 + SNAP && b1 <= a2 + SNAP;
}

/* the nearest pull for an edge pair: *best is the smallest move so far */
static void
consider(short edge, short target, short *best)
{
	short d = target - edge;

	if (d >= -SNAP && d <= SNAP &&
	  (*best == SNAP + 1 || (d < 0 ? -d : d) < (*best < 0 ? -*best : *best)))
		*best = d;
}

/* moves r (a window's outline) to the nearest edges */
static void
snap(Rect *r)
{
	Rect screen = (**GetGrayRgn()).rgnBBox;
	short dh = SNAP + 1, dv = SNAP + 1, i;
	Rect *o;

	/* the screen's edges */
	consider(r->left, screen.left, &dh);
	consider(r->right, screen.right, &dh);
	consider(r->top, screen.top, &dv);
	consider(r->bottom, screen.bottom, &dv);

	for (i = 0; i < nothers; i++) {
		o = &others[i];
		if (near_range(r->top, r->bottom, o->top, o->bottom)) {
			consider(r->left, o->right, &dh);	/* beside it */
			consider(r->right, o->left, &dh);
			consider(r->left, o->left, &dh);	/* lined up */
			consider(r->right, o->right, &dh);
		}
		if (near_range(r->left, r->right, o->left, o->right)) {
			consider(r->top, o->bottom, &dv);	/* above, below */
			consider(r->bottom, o->top, &dv);
			consider(r->top, o->top, &dv);		/* lined up */
			consider(r->bottom, o->bottom, &dv);
		}
	}
	OffsetRect(r, dh == SNAP + 1 ? 0 : dh, dv == SNAP + 1 ? 0 : dv);
}

/* the outlines of the other windows on screen */
static void
gather(WindowPtr w)
{
	WindowPeek p;

	nothers = 0;
	for (p = (WindowPeek)LMGetWindowList(); p && nothers < MAX_OTHERS;
	  p = p->nextWindow) {
		if ((WindowPtr)p == w || !p->visible)
			continue;
		others[nothers++] = (**p->strucRgn).rgnBBox;
	}
}

void
snap_drag_window(WindowPtr w, EventRecord *event)
{
	GrafPtr old_port, wport;
	RgnHandle outline, desk = GetGrayRgn();
	Rect start, now, drawn, limit;
	Point mouse;
	bool shown = false, moved = false;
	short dh, dv;

	if (!(event->modifiers & cmdKey))
		SelectWindow(w);

	start = (**((WindowPeek)w)->strucRgn).rgnBBox;
	gather(w);
	limit = (**desk).rgnBBox;
	InsetRect(&limit, 4, 4);

	outline = NewRgn();
	CopyRgn(((WindowPeek)w)->strucRgn, outline);
	drawn = start;

	GetPort(&old_port);
	GetWMgrPort(&wport);
	SetPort(wport);
	SetClip(desk);
	PenPat(&qd.gray);
	PenMode(patXor);

	while (StillDown()) {
		GetMouse(&mouse);	/* the Window Manager port is global */
		if (mouse.h < limit.left) mouse.h = limit.left;
		if (mouse.h > limit.right) mouse.h = limit.right;
		if (mouse.v < limit.top) mouse.v = limit.top;
		if (mouse.v > limit.bottom) mouse.v = limit.bottom;
		if (!moved && (mouse.h - event->where.h) * (mouse.h -
		  event->where.h) + (mouse.v - event->where.v) * (mouse.v -
		  event->where.v) < 9)
			continue;		/* not a drag yet */
		moved = true;

		now = start;
		OffsetRect(&now, mouse.h - event->where.h,
		  mouse.v - event->where.v);
		if (!option_down())
			snap(&now);
		if (shown && EqualRect(&now, &drawn))
			continue;

		if (shown)
			FrameRgn(outline);		/* erase the old one */
		OffsetRgn(outline, now.left - drawn.left, now.top - drawn.top);
		drawn = now;
		FrameRgn(outline);
		shown = true;
	}
	if (shown)
		FrameRgn(outline);

	PenNormal();
	SetPort(old_port);
	DisposeRgn(outline);

	if (!moved)
		return;
	dh = drawn.left - start.left;
	dv = drawn.top - start.top;
	if (dh == 0 && dv == 0)
		return;
	{
		/* MoveWindow wants the content's new top left */
		Rect content = (**((WindowPeek)w)->contRgn).rgnBBox;
		MoveWindow(w, content.left + dh, content.top + dv, false);
	}
}
