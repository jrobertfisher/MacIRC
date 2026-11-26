/*
 * MacIRC: the user list window, as in Ircle: the users of the channel whose
 * window is in front (ops in red, voiced users in blue), the channel's mode
 * switches, and buttons that act on the selected user.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#ifndef MACIRC_USERLIST_H
#define MACIRC_USERLIST_H

void userlist_init(void);

/* a channel's users or modes changed */
void userlist_changed(void);

/* File > Settings' "Show the Users window" */
void userlist_show(bool show);

/* the person selected in the Users window, or NULL */
const char *userlist_selected_nick(void);

#endif
