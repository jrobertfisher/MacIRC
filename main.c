/*
 * Copyright (c) 2021-2022 joshua stein <jcs@jcs.org>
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

#include <string.h>
#include <stdarg.h>
#include <AppleEvents.h>
#include <Gestalt.h>
#include "chatter.h"
#include "irc.h"
#include "settings.h"
#include "prefs_ui.h"
#include "tcp.h"
#include "util.h"
#include "debuglog.h"
#include "macentropy.h"
#include "inputline.h"
#include "sounds.h"
#include "dcc.h"
#include "winpos.h"
#include "userlist.h"
#include "snapdrag.h"
#include "fkeys.h"
#include "chanadmin.h"
#include "oper.h"
#include "conns.h"
#include "lists.h"

NMRec notification = { 0 };
struct settings settings;
/* MacIRC: false between a suspend event and the next resume, when Mac#IRC
   isn't the front program (a certificate question waits for the resume) */
bool macirc_resumed = true;
MenuHandle apple_menu, file_menu, edit_menu, view_menu, ignore_menu,
  window_menu;

#ifdef MALLOC_DEBUG
MenuHandle debug_menu;
#define DEBUG_MENU_DUMP_ID 999
static short xalloc_frefnum = 0;
size_t xalloc_printf(const char *format, ...);
#endif

void update_menu(void);
void handle_exit(void);
bool handle_menu(long menu_id);
void show_connect_dialog(void);
void network_idle(void);
void do_connect(struct server_entry *s);
void macirc_about(void);
static void install_ae_handlers(void);
static bool ae_quit_requested = false;

short
main(void)
{
	Handle mbar;
	EventRecord event;
	WindowPtr event_win;
	GrafPtr old_port;
	AppFile finder_file;
	struct focusable *found_focusable;
	short event_in, n;
	char key;
	long wait_ticks;
	short wait_type;
	
	dlog("main: start");
	SetApplLimit(GetApplLimit() - (1024 * 8));

	InitGraf(&thePort);
	InitFonts();
	FlushEvents(everyEvent, 0);
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(0);
	InitCursor();
	MaxApplZone();
	
	install_ae_handlers();	/* MacIRC: Quit from the Finder, kill, ... */
	dlog("main: toolbox ready");
	util_init();
	dlog("main: util_init done");
	_atexit(handle_exit);
	
	if (!(mbar = GetNewMBar(MBAR_ID)))
		panic("No mbar");
	SetMenuBar(mbar);
	if (!(apple_menu = GetMHandle(APPLE_MENU_ID)))
		panic("No Apple menu");
	AddResMenu(apple_menu, 'DRVR');
	if (!(file_menu = GetMHandle(FILE_MENU_ID)))
		panic("No File menu");
	if (!(edit_menu = GetMHandle(EDIT_MENU_ID)))
		panic("No Edit menu");
	if (!(view_menu = GetMHandle(VIEW_MENU_ID)))
		panic("No View menu");
	if (!(ignore_menu = GetMenu(IGNORE_MENU_ID)))
		panic("No Ignore menu");
	InsertMenu(ignore_menu, -1);
	if (!(window_menu = GetMenu(WINDOW_MENU_ID)))
		panic("No Window menu");
	update_menu();
	dlog("main: menus ready");
	winpos_load();		/* where the windows were */
	inputline_init();
	userlist_init();
	dcc_init();
	conns_init();
#ifdef MALLOC_DEBUG
	debug_menu = NewMenu(DEBUG_MENU_DUMP_ID, "\pDebug");
	AppendMenu(debug_menu, "\pDump Allocations");
	InsertMenu(debug_menu, 0);
#endif
	DrawMenuBar();

	/* MacIRC: randomness for TLS (sound input, clock jitter, a seed file;
	   asks for mouse movement the first time) */
	macentropy_init();
	sounds_init();		/* the Sounds folder next to MacIRC */
	modal_idle_hook = network_idle;
	dlog("main: loading settings");
	lists_load();		/* MacIRC: Settings > Lists */
	if (settings_load()) {
		dlog("main: settings loaded");
		/* connect to the default server (Settings > Servers) unless
		   cmd is held down (looked at without taking an event, so the
		   Finder's first Apple Event stays for the event loop) */
		EventAvail(0, &event);
		if ((event.modifiers & cmdKey) || !settings.autoconnect ||
		    settings_default_server() == NULL)
			show_connect_dialog();
		else
			do_connect(settings_default_server());
	} else {
		/* first launch: Settings, on the Servers tab */
		if (settings_dialog(TAB_SERVERS) && settings.autoconnect &&
		    settings_default_server())
			do_connect(settings_default_server());
	}
	/* File > Settings' "Show the Users window", now that it's loaded */
	userlist_show(settings.show_userlist);

	for (;;) {
		wait_type = WAIT_TYPE_BACKGROUND;
		for (n = 0; n < nfocusables; n++) {
			if (focusables[n]->wait_type)
				wait_type |= focusables[n]->wait_type(focusables[n]);
			else if (focusables[n]->visible)
				wait_type |= WAIT_TYPE_FOREGROUND;
		}

		if (wait_type & WAIT_TYPE_URGENT)
			wait_ticks = 0;
		else if (wait_type & WAIT_TYPE_FOREGROUND)
			wait_ticks = 5L;
		else
			wait_ticks = 60L;

		WaitNextEvent(everyEvent, &event, wait_ticks, 0L);
		
		switch (event.what) {
		case nullEvent:
			for (n = 0; n < nfocusables; n++) {
				if (focusables[n]->idle)
					focusables[n]->idle(focusables[n], &event);
			}
			break;
		case keyDown:
		case autoKey:
			key = event.message & charCodeMask;
			if (event.what == keyDown && fkeys_key(&event))
				break;		/* MacIRC: F1-F12, cmd-1 to cmd-0 */
			if ((event.modifiers & cmdKey) != 0 &&
			  handle_menu(MenuKey(key)) == true)
				break;
			if (nfocusables && focusables[0]->visible &&
			  focusables[0]->key_down)
				focusables[0]->key_down(focusables[0], &event);
			break;
		case mouseDown:			
			event_in = FindWindow(event.where, &event_win);
			found_focusable = focusable_find(event_win);

			if (found_focusable) {
				cancel_notification();
				focusable_show(found_focusable);
			}
			
			switch (event_in) {
			case inMenuBar:
				handle_menu(MenuSelect(event.where));
				break;
			case inSysWindow:
				SystemClick(&event, event_win);
				break;
			case inDrag:
				snap_drag_window(event_win, &event);
				break;
			case inGrow:
				if (found_focusable && found_focusable->resize)
					found_focusable->resize(found_focusable, &event);
				break;
			case inGoAway:
				if (TrackGoAway(event_win, event.where) && found_focusable)
					focusable_close(found_focusable);
				break;
			case inContent:
				if (found_focusable && found_focusable->mouse_down)
					found_focusable->mouse_down(found_focusable, &event);
				break;
			}
			
			update_menu();
			break;
		case updateEvt:
		case activateEvt:
			event_win = (WindowPtr)event.message;
			found_focusable = focusable_find(event_win);
			
			GetPort(&old_port);
			SetPort(event_win);
			
			if (event.what == updateEvt)
				BeginUpdate(event_win);
			
			if (found_focusable && found_focusable->update)
				found_focusable->update(found_focusable, &event);
			
			if (event.what == updateEvt)
				EndUpdate(event_win);
				
			SetPort(old_port);
			break;
		case kHighLevelEvent:
			/* MacIRC: Apple Events (see install_ae_handlers) */
			AEProcessAppleEvent(&event);
			if (ae_quit_requested) {
				ae_quit_requested = false;
				irc_quit_all();
				remember_windows();
				if (focusables_quit())
					macirc_quit();
			}
			break;
		case app4Evt:
			if (HiWord(event.message) & (1 << 8)) {
				/* multifinder suspend/resume */
				switch (event.message & (1 << 0)) {
				case 0:
					/* suspend */
					macirc_resumed = false;
					for (n = 0; n < nfocusables; n++) {
						if (focusables[n]->suspend)
							focusables[n]->suspend(focusables[n], &event);
					}
					break;
				case 1:
					/* resume */
					macirc_resumed = true;
					cancel_notification();
					for (n = 0; n < nfocusables; n++) {
						if (focusables[n]->resume)
							focusables[n]->resume(focusables[n], &event);
					}
					break;
				}
			}
			break;
		}
	}

	return 0;
}

/* File > Connect: choose a saved server */
/* MacIRC: services every connection (reading, answering the server's
   pings); used while a dialog is open */
void
network_idle(void)
{
	static bool busy = false;
	struct irc_connection *conn, *next;
	GrafPtr old;

	if (busy)
		return;
	busy = true;
	GetPort(&old);
	for (conn = SLIST_FIRST(&irc_connections_list); conn; conn = next) {
		next = SLIST_NEXT(conn, list);
		/* MacIRC: and the ones looking up or connecting */
		if (conn->state >= IRC_STATE_RESOLVING &&
		    conn->state != IRC_STATE_TLS_HANDSHAKE)
			irc_process(conn);
	}
	SetPort(old);
	busy = false;
}

void
show_connect_dialog(void)
{
	struct server_entry *s;

	s = connect_dialog();
	update_menu();
	if (s)
		do_connect(s);
}

void
do_connect(struct server_entry *s)
{
	chatter_init(s->host, s->port, settings_pw(s->password), settings.nick,
	  settings.ident, settings.realname, s->hide_motd, s->channels,
	  s->tls);
}

bool
handle_menu(long menu_id)
{
	size_t n;
	bool ret = false;
	bool quit = true;
	
	switch (HiWord(menu_id)) {
	case APPLE_MENU_ID:
		switch (LoWord(menu_id)) {
		case APPLE_MENU_ABOUT_ID:
			macirc_about();
			ret = true;
			break;
		default: {
			Str255 da;
			GrafPtr save_port;
			
			GetItem(apple_menu, LoWord(menu_id), &da);
			GetPort(&save_port);
			OpenDeskAcc(da);
			SetPort(save_port);
			
			ret = true;
			break;
		}
		}
		break;
	case FILE_MENU_ID:
		switch (LoWord(menu_id)) {
		case FILE_MENU_CONNECT_ID:
			show_connect_dialog();
			ret = true;
			break;
		case FILE_MENU_SETTINGS_ID:
			if (settings_dialog(-1)) {
				userlist_show(settings.show_userlist);
				chatter_apply_settings();
			}
			ret = true;
			break;
		case FILE_MENU_QUIT_ID:
			ret = true;
			if (!irc_ask_farewell())
				break;		/* MacIRC: cancelled */
			irc_quit_all();
			remember_windows();
			if (focusables_quit())
				macirc_quit();
			break;
		}
		break;
	case VIEW_MENU_ID:
		break;
	case IGNORE_MENU_ID: {
		short current;
		
		GetItemMark(ignore_menu, LoWord(menu_id), &current);
		
		switch (LoWord(menu_id)) {
		case IGNORE_MENU_JOINS_ID:
			if (current)
				settings.ignores &= ~(IGNORE_JOINS);
			else
				settings.ignores |= (IGNORE_JOINS);
			break;
		case IGNORE_MENU_QUITS_ID:
			if (current)
				settings.ignores &= ~(IGNORE_QUITS);
			else
				settings.ignores |= (IGNORE_QUITS);
			break;
		case IGNORE_MENU_NICKS_ID:
			if (current)
				settings.ignores &= ~(IGNORE_NICKS);
			else
				settings.ignores |= (IGNORE_NICKS);
			break;
		}
		settings_save(&settings);
		update_menu();
		ret = true;
		break;
	}
	case ADMIN_MENU_ID:
		/* MacIRC: Admin */
		if (LoWord(menu_id) == ADMIN_MENU_CHANNEL_ID)
			chanadmin_show();
		else if (LoWord(menu_id) == ADMIN_MENU_OPER_ID)
			oper_show();
		ret = true;
		break;
	case WINDOW_MENU_ID:
		switch (LoWord(menu_id)) {
		case WINDOW_MENU_HIDE_ID: {
			Str255 text;
			struct focusable **tfocusables = NULL;
			
			/* hiding and showing adjusts order, so duplicate order */
			tfocusables = xmalloc(sizeof(struct focusable *) * nfocusables);
			memcpy(tfocusables, focusables, sizeof(struct focusable *) *
			  nfocusables);
			
			GetItem(window_menu, WINDOW_MENU_HIDE_ID, &text);
			if (memcmp((char *)text + 1, "Hide", 4) == 0) {
				for (n = 0; n < nfocusables; n++) {
					if (tfocusables[n]->visible)
						focusable_hide(tfocusables[n]);
				}
			} else {
				for (n = 0; n < nfocusables; n++) {
					if (!tfocusables[n]->visible)
						focusable_show(tfocusables[n]);
				}
			}
			
			xfree(&tfocusables);
			update_menu();
			ret = true;
			break;
		}
		default:
			if (LoWord(menu_id) == WINDOW_MENU_DCC_ID) {
				dcc_show();
				ret = true;
				break;
			}
			if (LoWord(menu_id) == WINDOW_MENU_CONNS_ID) {
				conns_show();
				ret = true;
				break;
			}
			if (LoWord(menu_id) >= WINDOW_MENU_N_ID) {
				/* MacIRC: items follow the list of chat windows */
				struct chatter *w =
				  chatter_for_window_item(LoWord(menu_id));
				if (w != NULL)
					focusable_show(w->focusable);
				ret = true;
			}
		}
		break;
#ifdef MALLOC_DEBUG
	case DEBUG_MENU_DUMP_ID:
		switch (LoWord(menu_id)) {
		case 1: {
			Str255 vname;
			short error, vrefnum;
			
			error = GetVol(&vname, &vrefnum);
			if (error)
				panic("Failed to get volume: %d", error);
			PtoCstr(vname);
			strlcat((char *)vname, ":", sizeof(vname));
			strlcat((char *)vname, PROGRAM_NAME, sizeof(vname));
			strlcat((char *)vname, "_xalloc.txt", sizeof(vname));
			CtoPstr(vname);
			
			error = Create(vname, vrefnum, 'TEXT', 'TEXT');
			if (error && error != dupFNErr)
				panic("Failed to create file: %d", error);
			error = FSOpen(vname, vrefnum, &xalloc_frefnum);
			if (error)
				panic("Failed to open file: %d", error);
			error = SetEOF(xalloc_frefnum, 0);
			if (error)
				panic("Failed to truncate file: %d", error);

			xalloc_print(xalloc_printf);
			FSClose(xalloc_frefnum);
			break;
		}
		}
		ret = true;
		break;
#endif
	}
	
	if (!ret && nfocusables && focusables[0]->visible &&
	  focusables[0]->menu)
		ret = focusables[0]->menu(focusables[0], HiWord(menu_id),
		  LoWord(menu_id));

	HiliteMenu(0);
	return ret;
}

#ifdef MALLOC_DEBUG
size_t
xalloc_printf(const char *format, ...)
{
	static char buf[256];
	short error;
	va_list va;
	size_t len;
	
	va_start(va, format);
	len = vsnprintf(buf, sizeof(buf), format, va);
	va_end(va);
	
	error = FSWrite(xalloc_frefnum, &len, buf);
	if (error)
		panic("Failed to write: %d", error);
		
	len = 1;
	error = FSWrite(xalloc_frefnum, &len, "\r");
	if (error)
		panic("Failed to write: %d", error);
		
	return len;
}
#endif

void
update_menu(void)
{
	short n;
	bool hidden = false;
	
	for (n = 0; n < nfocusables; n++) {
		if (!focusables[n]->visible) {
			hidden = true;
			break;
		}
	}
	
	EnableItem(view_menu, WINDOW_MENU_HIDE_ID);

	if (hidden)
		DisableItem(view_menu, VIEW_MENU_CLOSE_ID);
	
	CheckItem(ignore_menu, IGNORE_MENU_JOINS_ID,
	  !!(settings.ignores & IGNORE_JOINS));
	CheckItem(ignore_menu, IGNORE_MENU_QUITS_ID,
	  !!(settings.ignores & IGNORE_QUITS));
	CheckItem(ignore_menu, IGNORE_MENU_NICKS_ID,
	  !!(settings.ignores & IGNORE_NICKS));

	if (hidden)
		SetItem(window_menu, WINDOW_MENU_HIDE_ID, "\pShow Windows");
	else
		SetItem(window_menu, WINDOW_MENU_HIDE_ID, "\pHide Windows");

	if (nfocusables && focusables[0]->visible &&
	  focusables[0]->update_menu) {
		focusables[0]->update_menu(focusables[0]);
		return;
	}
	
	DisableItem(edit_menu, EDIT_MENU_CUT_ID);
	DisableItem(edit_menu, EDIT_MENU_COPY_ID);
	DisableItem(edit_menu, EDIT_MENU_PASTE_ID);
	
	if (hidden)
		EnableItem(window_menu, WINDOW_MENU_HIDE_ID);
	else
		DisableItem(window_menu, WINDOW_MENU_HIDE_ID);
}

/* ------------------------------------------------------------------ */
/* MacIRC: the four Apple Events every application that takes them must  */
/* handle. The one that matters is Quit: the Finder sends it at Shut Down */
/* and Restart, and so do MacShell's kill and AppleScript. It quits as    */
/* the Quit menu item does, with the usual farewell message and without   */
/* asking for one, as nobody may be at the Mac.                           */
/* ------------------------------------------------------------------ */

static pascal OSErr
ae_open_app(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
	(void)ev; (void)reply; (void)refcon;
	return noErr;
}

static pascal OSErr
ae_not_handled(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
	(void)ev; (void)reply; (void)refcon;
	return errAEEventNotHandled;	/* Mac#IRC has no documents */
}

static pascal OSErr
ae_quit(const AppleEvent *ev, AppleEvent *reply, long refcon)
{
	(void)ev; (void)reply; (void)refcon;
	/* quit from the event loop, once this event has been answered */
	ae_quit_requested = true;
	return noErr;
}

static void
install_ae_handlers(void)
{
	long resp;

	if (Gestalt(gestaltAppleEventsAttr, &resp) != noErr ||
	  !(resp & (1L << gestaltAppleEventsPresent)))
		return;			/* System 6 */
	AEInstallEventHandler(kCoreEventClass, kAEOpenApplication,
	  NewAEEventHandlerUPP(ae_open_app), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
	  NewAEEventHandlerUPP(ae_not_handled), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments,
	  NewAEEventHandlerUPP(ae_not_handled), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEQuitApplication,
	  NewAEEventHandlerUPP(ae_quit), 0, false);
}

/* MacIRC: quits, running handle_exit first: Retro68 doesn't run atexit
   handlers when an application quits with ExitToShell, so the seed and
   window positions weren't saved at quit */
void
macirc_quit(void)
{
	handle_exit();
	ExitToShell();
}

/* MacIRC: notes where every window is, before quitting closes them */
void
remember_windows(void)
{
	struct chatter *w;
	char key[64];

	SLIST_FOREACH(w, &chatters_list, list) {
		chatter_winpos_key(w, key, sizeof(key));
		winpos_remember(key, w->win);
	}
}

void
handle_exit(void)
{
	static bool done = false;

	if (done)
		return;
	done = true;

	macentropy_save_seed();      /* MacIRC: keep randomness for next time */
	remember_windows();
	focusables_quit();
	winpos_save();
	
	while (!SLIST_EMPTY(&irc_connections_list))
		irc_dealloc_connection(SLIST_FIRST(&irc_connections_list));
}

void
notify(struct focusable *focusable, char *msg, char *titlefmt, ...)	
{
	(void)msg;
	(void)titlefmt;
	if (focusable && !focusable->visible) {
		memset(&notification, 0, sizeof(notification));
		notification.qType = nmType;
		notification.nmMark = 1;
		notification.nmSound = (Handle)-1;
		notification.nmIcon = GetResource('SICN', NOTIFICATION_ICON_ID);
		NMInstall(&notification);
	}
}

void
cancel_notification(void)
{
	if (notification.qType)
		NMRemove(&notification);
	memset(&notification, 0, sizeof(notification));
}

/* MacIRC: About, laid out like MacShell's (macirc.r): the icon, the
   version and the project page. A click or a key closes it. */
void
macirc_about(void)
{
	DialogPtr dp;
	EventRecord ev;
	GrafPtr old_port;

	GetPort(&old_port);
	dp = GetNewDialog(ABOUT_DLOG_ID, 0L, (WindowPtr)-1L);
	if (dp == NULL)
		return;
	ShowWindow(dp);
	SetPort(dp);
	DrawDialog(dp);
	FlushEvents(mDownMask | keyDownMask | mUpMask, 0);
	for (;;) {
		if (!WaitNextEvent(mDownMask | keyDownMask | updateMask, &ev, 20, NULL))
			continue;
		if (ev.what == updateEvt && (DialogPtr)ev.message == dp) {
			BeginUpdate(dp);
			DrawDialog(dp);
			EndUpdate(dp);
		} else if (ev.what == mouseDown) {
			WindowPtr w;
			/* the title bar drags it; any other click closes it */
			if (FindWindow(ev.where, &w) == inDrag && w == dp)
				DragWindow(dp, ev.where, &screenBits.bounds);
			else
				break;
		} else if (ev.what == keyDown)
			break;
	}
	DisposDialog(dp);
	SetPort(old_port);
}
