/*
 * MacIRC: dragging windows with magnetic edges. See snapdrag.c.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_SNAPDRAG_H
#define MACIRC_SNAPDRAG_H

/* DragWindow, but the outline snaps to other windows and the screen */
void snap_drag_window(WindowPtr w, EventRecord *event);

#endif
