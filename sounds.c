/*
 * MacIRC: sounds. Every file in the "Sounds" folder next to MacIRC that
 * has 'snd ' resources (System 7 sound files, or any resource file with
 * sounds in it) is opened at launch, so dropping a sound file there makes
 * it available in Settings > Sounds, along with the system's sounds.
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <string.h>
#include <Processes.h>
#include <Sound.h>
#include <Resources.h>
#include "settings.h"
#include "sounds.h"
#include "util.h"

#define MAX_SOUND_FILES	64

static short sound_files[MAX_SOUND_FILES];
static short nsound_files;

static void
pstr(Str255 out, const char *s)
{
	out[0] = strlen(s) > 255 ? 255 : strlen(s);
	memcpy(out + 1, s, out[0]);
}

void
sounds_init(void)
{
	ProcessSerialNumber psn = { 0, kCurrentProcess };
	ProcessInfoRec info;
	FSSpec app, spec;
	CInfoPBRec pb;
	Str255 name;
	long dirid;
	short i, ref, cur = CurResFile();

	memset(&info, 0, sizeof(info));
	info.processInfoLength = sizeof(info);
	info.processAppSpec = &app;
	if (GetProcessInformation(&psn, &info) != noErr)
		return;

	/* the Sounds folder's directory ID */
	memset(&pb, 0, sizeof(pb));
	pb.dirInfo.ioNamePtr = (StringPtr)"\pSounds";
	pb.dirInfo.ioVRefNum = app.vRefNum;
	pb.dirInfo.ioDrDirID = app.parID;
	if (PBGetCatInfoSync(&pb) != noErr || !(pb.dirInfo.ioFlAttrib & 0x10))
		return;
	dirid = pb.dirInfo.ioDrDirID;

	for (i = 1; nsound_files < MAX_SOUND_FILES; i++) {
		memset(&pb, 0, sizeof(pb));
		name[0] = 0;
		pb.hFileInfo.ioNamePtr = name;
		pb.hFileInfo.ioVRefNum = app.vRefNum;
		pb.hFileInfo.ioDirID = dirid;
		pb.hFileInfo.ioFDirIndex = i;
		if (PBGetCatInfoSync(&pb) != noErr)
			break;
		if (pb.hFileInfo.ioFlAttrib & 0x10)
			continue;		/* a folder */
		if (FSMakeFSSpec(app.vRefNum, dirid, name, &spec) != noErr)
			continue;
		ref = FSpOpenResFile(&spec, fsRdPerm);
		if (ref == -1)
			continue;
		UseResFile(ref);
		if (Count1Resources('snd ') > 0)
			sound_files[nsound_files++] = ref;
		else
			CloseResFile(ref);
	}
	/* searches start at MacIRC again (they don't see these files; the
	   functions below look in them directly) */
	UseResFile(cur);
}

void
sounds_append_menu(MenuHandle m)
{
	short f, n, count, id, cur = CurResFile();
	ResType type;
	Handle h;
	Str255 name, other;
	short i;
	bool dup;

	/* the system's sounds (and MacIRC's own) */
	AppendResMenu(m, 'snd ');
	SetResLoad(false);
	for (f = 0; f < nsound_files; f++) {
		UseResFile(sound_files[f]);
		count = Count1Resources('snd ');
		for (n = 1; n <= count; n++) {
			h = Get1IndResource('snd ', n);
			if (h == NULL)
				continue;
			GetResInfo(h, &id, &type, name);
			if (name[0] == 0)
				continue;
			dup = false;
			for (i = 1; i <= CountMenuItems(m) && !dup; i++) {
				GetMenuItemText(m, i, other);
				dup = EqualString(name, other, false, false);
			}
			if (!dup) {
				AppendMenu(m, "\px");
				SetMenuItemText(m, CountMenuItems(m), name);
			}
		}
	}
	SetResLoad(true);
	UseResFile(cur);
}

void
sounds_play(const char *name)
{
	Str255 p;
	Handle h = NULL;
	short f, cur = CurResFile();

	if (name == NULL || name[0] == '\0') {
		SysBeep(10);
		return;
	}
	pstr(p, name);
	for (f = 0; f < nsound_files && h == NULL; f++) {
		UseResFile(sound_files[f]);
		h = Get1NamedResource('snd ', p);
	}
	UseResFile(cur);
	if (h == NULL)
		h = GetNamedResource('snd ', p);
	if (h == NULL) {
		SysBeep(10);
		return;
	}
	HLock(h);
	SndPlay(NULL, (SndListHandle)h, false);
	HUnlock(h);
	HPurge(h);
}

void
sounds_event(short event)
{
	if (event < 0 || event >= MAX_SOUNDS)
		return;
	if (!settings.sounds || !settings.sound_on[event])
		return;
	sounds_play(settings.sound_name[event]);
}
