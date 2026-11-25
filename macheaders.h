/*
 * MacIRC: THINK C included the whole Mac Toolbox in every file ("MacHeaders")
 * and Wallops relies on that. This does the same for GCC/Retro68; CMake
 * passes it with -include.
 */
#ifndef MACIRC_MACHEADERS_H
#define MACIRC_MACHEADERS_H

/* the Toolbox's old routine names (GetMHandle, AddResMenu, DisposDialog...) */
#define OLDROUTINENAMES 1
#define OLDROUTINELOCATIONS 1

#include <MacTypes.h>
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Controls.h>
#include <ControlDefinitions.h>
#include <Events.h>
#include <Resources.h>
#include <Memory.h>
#include <Files.h>
#include <Folders.h>
#include <Devices.h>
#include <OSUtils.h>
#include <ToolUtils.h>
#include <TextUtils.h>
#include <Lists.h>
#include <Scrap.h>
#include <Notification.h>
#include <Processes.h>
#include <Gestalt.h>
#include <Sound.h>
#include <Script.h>
#include <Errors.h>
#include <Timer.h>
#include <Traps.h>
#include <Packages.h>
#include <StandardFile.h>
#include <Icons.h>
#include <SegLoad.h>
#include <LowMem.h>
#include <MacTCP.h>

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>

/* Wallops brings its own strcasecmp/strncasecmp returning short; keep them
   apart from the C library's */
#define strcasecmp  wallops_strcasecmp
#define strncasecmp wallops_strncasecmp

/* THINK C's QuickDraw globals and conveniences */
#define thePort     qd.thePort
#define screenBits  qd.screenBits
#define arrow       qd.arrow
#define CtoPstr(s)  c2pstr((char *)(s))
#define PtoCstr(s)  p2cstr((StringPtr)(s))
#define _atexit     atexit
#ifndef _GestaltDispatch
#define _GestaltDispatch _Gestalt
#endif
#define Ticks       TickCount()
/* the old Dialog Manager item numbers */
#ifndef OK
#define OK          kStdOkItemIndex
#define Cancel      kStdCancelItemIndex
#endif

#endif
