/*
 * Mac#IRC Installer: installs or removes Mac#IRC on a chosen disk, as
 * MacNTP's installer does. Shows the licenses first.
 *
 *   <Documents>:macirc:Mac#IRC      the application
 *   <Documents>:macirc:Read Me      (SimpleText)
 *   <Documents>:macirc:License      (SimpleText)
 *   <Documents>:macirc:Sounds:      for sound files (empty)
 *   <Documents>:macirc:Downloads:   where DCC transfers go (empty)
 *
 * <Documents> is the disk's Documents folder (Mac OS 8 and later), or the
 * top of the disk where there isn't one (System 7).
 *
 * The files travel inside this application as resources:
 *   'MIfk' 128   the application's resource fork (its data fork is empty)
 *   'TEXT' 128   the licenses (also shown before installing)
 *   'TEXT' 129   the Read Me
 *
 * Copyright (c) 2026 Rob Fisher. ISC license (see LICENSE).
 */
#include <Controls.h>
#include <ControlDefinitions.h>
#include <Dialogs.h>
#include <Events.h>
#include <Files.h>
#include <Folders.h>
#include <Fonts.h>
#include <Gestalt.h>
#include <Memory.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include <Windows.h>
#include <string.h>

enum {
	kDialogID	= 128,
	kInstallBtn	= 1,
	kQuitBtn	= 2,
	kRemoveBtn	= 3,
	kDiskPopup	= 4,
	kStatusText	= 5,
	kMaxDisks	= 20,
	kLicenseText	= 128,
	kReadMeText	= 129,
	kAppFork	= 128
};

#define FOLDER_NAME	"\pmacirc"
#define APP_NAME	"\pMac#IRC"
#define APP_CREATOR	'MIRC'
#define README_NAME	"\pRead Me"
#define LICENSE_NAME	"\pLicense"

static short gDisks[kMaxDisks];		/* vRefNums, in menu order */
static short gDiskCount;

/* ------------------------------------------------------------------ */
/* Pascal strings                                                      */
/* ------------------------------------------------------------------ */

static void
PStrAppend(StringPtr dst, ConstStringPtr src)
{
	short n = src[0];

	if (dst[0] + n > 255)
		n = 255 - dst[0];
	BlockMoveData(src + 1, dst + 1 + dst[0], n);
	dst[0] += n;
}

static void
PStrAppendC(StringPtr dst, const char *src)
{
	size_t n = strlen(src);

	if (dst[0] + n > 255)
		n = 255 - dst[0];
	BlockMoveData(src, dst + 1 + dst[0], n);
	dst[0] += n;
}

static void
PStrCopyC(StringPtr dst, const char *src)
{
	dst[0] = 0;
	PStrAppendC(dst, src);
}

static void
PStrAppendNum(StringPtr dst, long n)
{
	Str255 s;

	NumToString(n, s);
	PStrAppend(dst, s);
}

/* ------------------------------------------------------------------ */
/* the license window                                                  */
/* ------------------------------------------------------------------ */

static TEHandle gTE;
static ControlHandle gScroll;
static short gLineHeight;

static void
ScrollTo(short value)
{
	short old = GetControlValue(gScroll);

	if (value < 0)
		value = 0;
	if (value > GetControlMaximum(gScroll))
		value = GetControlMaximum(gScroll);
	SetControlValue(gScroll, value);
	TEScroll(0, (old - value) * gLineHeight, gTE);
}

static pascal void
ScrollAction(ControlHandle c, short part)
{
	short page = ((**gTE).viewRect.bottom - (**gTE).viewRect.top) /
	  gLineHeight - 1;
	short v = GetControlValue(c);

	switch (part) {
	case kControlUpButtonPart:	ScrollTo(v - 1); break;
	case kControlDownButtonPart:	ScrollTo(v + 1); break;
	case kControlPageUpPart:	ScrollTo(v - page); break;
	case kControlPageDownPart:	ScrollTo(v + page); break;
	}
}

/* shows the licenses; true if Agree is clicked */
static Boolean
LicenseAgreed(void)
{
	WindowPtr w;
	Rect r, view, text;
	ControlHandle agree, disagree;
	ControlActionUPP action = NewControlActionUPP(ScrollAction);
	Handle h = GetResource('TEXT', kLicenseText);
	FontInfo fi;
	short lines, visible, result = -1;
	EventRecord ev;

	if (!h)
		return true;			/* nothing to show */
	SetRect(&r, 0, 0, 540, 360);
	OffsetRect(&r, (qd.screenBits.bounds.right - 540) / 2, 50);
	w = NewWindow(NULL, &r, "\pMac#IRC License Agreement", true,
	  movableDBoxProc, (WindowPtr)-1, false, 0);
	SetPort(w);

	SetRect(&view, 16, 40, 508, 310);
	text = view;
	InsetRect(&text, 4, 4);
	TextFont(kFontIDMonaco);	/* the notices are laid out in columns */
	TextSize(9);
	GetFontInfo(&fi);
	gLineHeight = fi.ascent + fi.descent + fi.leading;
	gTE = TENew(&text, &text);
	HLock(h);
	TESetText(*h, GetHandleSize(h), gTE);
	HUnlock(h);
	TECalText(gTE);
	lines = (**gTE).nLines;
	visible = (text.bottom - text.top) / gLineHeight;

	SetRect(&r, view.right, view.top, view.right + 16, view.bottom);
	gScroll = NewControl(w, &r, "\p", true, 0, 0,
	  lines > visible ? lines - visible : 0, scrollBarProc, 0);
	SetRect(&r, 428, 322, 508, 342);
	agree = NewControl(w, &r, "\pAgree", true, 0, 0, 1, pushButProc, 0);
	SetRect(&r, 330, 322, 410, 342);
	disagree = NewControl(w, &r, "\pDisagree", true, 0, 0, 1,
	  pushButProc, 0);

	while (result < 0) {
		if (!WaitNextEvent(everyEvent, &ev, 20, NULL))
			continue;
		switch (ev.what) {
		case updateEvt:
			if ((WindowPtr)ev.message != w)
				break;
			BeginUpdate(w);
			EraseRect(&w->portRect);
			TextFont(systemFont);
			TextSize(12);
			MoveTo(16, 26);
			DrawString("\pPlease read the license agreement. Click "
			  "Agree to install Mac#IRC.");
			TextFont(kFontIDMonaco);
			TextSize(9);
			FrameRect(&view);
			TEUpdate(&view, gTE);
			DrawControls(w);
			/* the default button outline goes on Agree */
			PenSize(3, 3);
			SetRect(&r, 424, 318, 512, 346);
			FrameRoundRect(&r, 16, 16);
			PenNormal();
			EndUpdate(w);
			break;
		case mouseDown: {
			WindowPtr hit;
			short part = FindWindow(ev.where, &hit);

			if (hit != w)
				break;
			if (part == inDrag) {
				DragWindow(w, ev.where, &qd.screenBits.bounds);
			} else if (part == inContent) {
				ControlHandle c;
				Point p = ev.where;

				GlobalToLocal(&p);
				part = FindControl(p, w, &c);
				if (c == gScroll) {
					if (part == kControlIndicatorPart) {
						short before =
						  GetControlValue(gScroll);
						TrackControl(c, p, NULL);
						TEScroll(0, (before -
						  GetControlValue(gScroll)) *
						  gLineHeight, gTE);
					} else if (part)
						TrackControl(c, p, action);
				} else if (c == agree &&
				  TrackControl(c, p, NULL))
					result = 1;
				else if (c == disagree &&
				  TrackControl(c, p, NULL))
					result = 0;
			}
			break;
		}
		case keyDown:
		case autoKey: {
			char ch = (char)(ev.message & charCodeMask);

			if (ch == 0x1B || ((ev.modifiers & cmdKey) &&
			  ch == '.'))
				result = 0;		/* Esc, Cmd-. */
			else if (ch == 0x03 || ch == 0x0D)
				result = 1;		/* Return, Enter */
			else if (ch == 0x1E)
				ScrollTo(GetControlValue(gScroll) - 1);
			else if (ch == 0x1F)
				ScrollTo(GetControlValue(gScroll) + 1);
			else if (ch == 0x0B)
				ScrollTo(GetControlValue(gScroll) - visible);
			else if (ch == 0x0C)
				ScrollTo(GetControlValue(gScroll) + visible);
			break;
		}
		}
	}
	TEDispose(gTE);
	DisposeWindow(w);
	ReleaseResource(h);
	return result == 1;
}

/* ------------------------------------------------------------------ */
/* the main dialog                                                     */
/* ------------------------------------------------------------------ */

static Handle
Item(DialogPtr d, short i)
{
	short type;
	Handle h;
	Rect r;

	GetDialogItem(d, i, &type, &h, &r);
	return h;
}

static void
Status(DialogPtr d, ConstStringPtr s)
{
	SetDialogItemText(Item(d, kStatusText), s);
}

/* the System 7 popup control keeps its menu in its private data */
static MenuHandle
PopupMenu(ControlHandle popup)
{
	PopupPrivateDataHandle data =
	  (PopupPrivateDataHandle)(**popup).contrlData;

	return data ? (**data).mHandle : NULL;
}

/* the disk menu: mounted disks that aren't locked; the startup disk first
   chosen */
static void
BuildDiskMenu(DialogPtr d)
{
	ControlHandle popup = (ControlHandle)Item(d, kDiskPopup);
	MenuHandle menu = PopupMenu(popup);
	HParamBlockRec pb;
	Str255 name;
	short index, startupVRef = 0, selected = 1;
	long dirID;

	if (!menu)
		return;
	while (CountMenuItems(menu) > 0)
		DeleteMenuItem(menu, 1);
	FindFolder(kOnSystemDisk, kSystemFolderType, kDontCreateFolder,
	  &startupVRef, &dirID);

	gDiskCount = 0;
	for (index = 1; gDiskCount < kMaxDisks; index++) {
		memset(&pb, 0, sizeof pb);
		pb.volumeParam.ioNamePtr = name;
		pb.volumeParam.ioVolIndex = index;
		if (PBHGetVInfoSync(&pb) != noErr)
			break;
		if (pb.volumeParam.ioVAtrb & 0x8080)
			continue;		/* locked */
		AppendMenu(menu, "\px");	/* then the name, literally */
		SetMenuItemText(menu, CountMenuItems(menu), name);
		gDisks[gDiskCount++] = pb.volumeParam.ioVRefNum;
		if (pb.volumeParam.ioVRefNum == startupVRef)
			selected = gDiskCount;
	}
	SetControlMaximum(popup, gDiskCount > 0 ? gDiskCount : 1);
	SetControlValue(popup, selected);
	if (gDiskCount == 0) {
		AppendMenu(menu, "\p(no disk to install on)");
		HiliteControl((ControlHandle)Item(d, kInstallBtn), 255);
		HiliteControl((ControlHandle)Item(d, kRemoveBtn), 255);
	}
	Draw1Control(popup);
}

static short
ChosenDisk(DialogPtr d, StringPtr name)
{
	ControlHandle popup = (ControlHandle)Item(d, kDiskPopup);
	short i = GetControlValue(popup);
	MenuHandle menu = PopupMenu(popup);

	if (i < 1 || i > gDiskCount)
		return 0;
	if (name && menu)
		GetMenuItemText(menu, i, name);
	return gDisks[i - 1];
}

/* ------------------------------------------------------------------ */
/* the files                                                           */
/* ------------------------------------------------------------------ */

/* where the macirc folder goes: the disk's Documents folder, or its top
   where there's no Documents folder */
static long
ParentID(short vRefNum)
{
	short fv;
	long dir;

	if (FindFolder(vRefNum, kDocumentsFolderType, kDontCreateFolder, &fv,
	  &dir) == noErr && fv == vRefNum)
		return dir;
	return fsRtDirID;
}

/* the macirc folder: its directory ID */
static OSErr
FolderID(short vRefNum, Boolean create, long *dirID)
{
	CInfoPBRec pb;
	OSErr err;

	memset(&pb, 0, sizeof(pb));
	pb.dirInfo.ioNamePtr = (StringPtr)FOLDER_NAME;
	pb.dirInfo.ioVRefNum = vRefNum;
	pb.dirInfo.ioDrDirID = ParentID(vRefNum);
	err = PBGetCatInfoSync(&pb);
	if (err == noErr) {
		if (!(pb.dirInfo.ioFlAttrib & ioDirMask))
			return dupFNErr;	/* a file by that name */
		*dirID = pb.dirInfo.ioDrDirID;
		return noErr;
	}
	if (err != fnfErr || !create)
		return err;
	return DirCreate(vRefNum, ParentID(vRefNum), FOLDER_NAME, dirID);
}

/* a folder inside the macirc folder, made if it isn't there */
static OSErr
SubFolder(short vRefNum, long parent, ConstStr255Param name)
{
	long id;
	OSErr err = DirCreate(vRefNum, parent, name, &id);

	return err == dupFNErr ? noErr : err;
}

static OSErr
WriteFork(const FSSpec *spec, Boolean rsrc, Handle h)
{
	short ref;
	long len = h ? GetHandleSize(h) : 0;
	OSErr err = rsrc ? FSpOpenRF(spec, fsWrPerm, &ref) :
	  FSpOpenDF(spec, fsWrPerm, &ref);

	if (err)
		return err;
	if (len > 0) {
		HLock(h);
		err = FSWrite(ref, &len, *h);
		HUnlock(h);
	}
	if (!err)
		err = SetEOF(ref, len);
	FSClose(ref);
	return err;
}

/* writes a file (replacing one there): its resource fork or data fork from
   a resource here */
static OSErr
WriteFile(short vRefNum, long dirID, ConstStr255Param name, OSType type,
  OSType creator, Boolean rsrc, ResType resType, short resID,
  Boolean *replaced)
{
	FSSpec spec;
	FInfo fi;
	Handle h;
	OSErr err = FSMakeFSSpec(vRefNum, dirID, name, &spec);

	if (replaced)
		*replaced = false;
	if (err == noErr) {			/* an older copy is there */
		err = FSpDelete(&spec);
		if (err)
			return err;
		if (replaced)
			*replaced = true;
	} else if (err != fnfErr)
		return err;

	h = Get1Resource(resType, resID);
	if (!h)
		return resNotFound;
	err = FSpCreate(&spec, creator, type, smSystemScript);
	if (!err)
		err = WriteFork(&spec, rsrc, h);
	if (!err && rsrc && FSpGetFInfo(&spec, &fi) == noErr) {
		/* show its icon */
		fi.fdFlags = (fi.fdFlags | kHasBundle) & ~kHasBeenInited;
		err = FSpSetFInfo(&spec, &fi);
	}
	ReleaseResource(h);
	if (err)
		FSpDelete(&spec);	/* don't leave half a file behind */
	return err;
}

static void
Explain(StringPtr msg, OSErr err, Boolean installing)
{
	PStrCopyC(msg, installing ? "Couldn't install Mac#IRC" :
	  "Couldn't remove Mac#IRC");
	if (err == fBsyErr)
		PStrAppendC(msg, ": it's open. Quit Mac#IRC and try again.");
	else if (err == wPrErr || err == vLckdErr)
		PStrAppendC(msg, ": the disk is locked.");
	else if (err == dskFulErr)
		PStrAppendC(msg, ": the disk is full.");
	else if (err == dupFNErr)
		PStrAppendC(msg, ": there's a file called \"macirc\" where its "
		  "folder goes.");
	else {
		PStrAppendC(msg, " (error ");
		PStrAppendNum(msg, err);
		PStrAppendC(msg, ").");
	}
}

static void
DoInstall(DialogPtr d)
{
	Str255 disk, msg;
	short vRefNum = ChosenDisk(d, disk);
	Boolean replaced = false;
	long dirID;
	OSErr err;

	if (!vRefNum)
		return;
	SetCursor(*GetCursor(watchCursor));
	err = FolderID(vRefNum, true, &dirID);
	if (!err)
		err = WriteFile(vRefNum, dirID, APP_NAME, 'APPL', APP_CREATOR,
		  true, 'MIfk', kAppFork, &replaced);
	if (!err)
		err = WriteFile(vRefNum, dirID, README_NAME, 'TEXT', 'ttxt',
		  false, 'TEXT', kReadMeText, NULL);
	if (!err)
		err = WriteFile(vRefNum, dirID, LICENSE_NAME, 'TEXT', 'ttxt',
		  false, 'TEXT', kLicenseText, NULL);
	if (!err)
		err = SubFolder(vRefNum, dirID, "\pSounds");
	if (!err)
		err = SubFolder(vRefNum, dirID, "\pDownloads");
	InitCursor();
	if (err) {
		Explain(msg, err, true);
		Status(d, msg);
		return;
	}
	PStrCopyC(msg, replaced ? "Mac#IRC was updated in the macirc "
	  "folder on \"" : "Mac#IRC is installed in the macirc folder on \"");
	PStrAppend(msg, disk);
	PStrAppendC(msg, "\". Open it, and its Settings window asks for "
	  "your nick and a server. Your settings and passwords are kept "
	  "when you update.");
	Status(d, msg);
}

/* deletes a file in the macirc folder (fine if it isn't there) */
static OSErr
RemoveFile(short vRefNum, long dirID, ConstStr255Param name, Boolean *gone)
{
	OSErr err = HDelete(vRefNum, dirID, name);

	if (err == noErr && gone)
		*gone = true;
	return err == fnfErr ? noErr : err;
}

/* deletes a folder if it's empty (one with things in it stays) */
static void
RemoveEmptyFolder(short vRefNum, long dirID, ConstStr255Param name)
{
	HDelete(vRefNum, dirID, name);
}

static void
DoRemove(DialogPtr d)
{
	Str255 disk, msg;
	short vRefNum = ChosenDisk(d, disk);
	Boolean gone = false;
	long dirID;
	OSErr err;

	if (!vRefNum)
		return;
	if (FolderID(vRefNum, false, &dirID) != noErr) {
		PStrCopyC(msg, "Mac#IRC isn't installed on \"");
		PStrAppend(msg, disk);
		PStrAppendC(msg, "\" (there's no macirc folder in its Documents "
		  "folder).");
		Status(d, msg);
		return;
	}
	err = RemoveFile(vRefNum, dirID, APP_NAME, &gone);
	if (!err)
		err = RemoveFile(vRefNum, dirID, README_NAME, NULL);
	if (!err)
		err = RemoveFile(vRefNum, dirID, LICENSE_NAME, NULL);
	if (err) {
		Explain(msg, err, false);
		Status(d, msg);
		return;
	}
	/* Sounds and Downloads, and then the folder, if they're empty */
	RemoveEmptyFolder(vRefNum, dirID, "\pSounds");
	RemoveEmptyFolder(vRefNum, dirID, "\pDownloads");
	RemoveEmptyFolder(vRefNum, ParentID(vRefNum), FOLDER_NAME);
	if (gone) {
		PStrCopyC(msg, "Mac#IRC was removed from \"");
		PStrAppend(msg, disk);
		PStrAppendC(msg, "\". Your settings (in the Preferences "
		  "folder), sounds and downloads were kept.");
	} else {
		PStrCopyC(msg, "Mac#IRC isn't installed on \"");
		PStrAppend(msg, disk);
		PStrAppendC(msg, "\".");
	}
	Status(d, msg);
}

/* ------------------------------------------------------------------ */

int
main(void)
{
	DialogPtr d;
	short hit = 0;
	long resp;

	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(NULL);
	FlushEvents(everyEvent, 0);
	InitCursor();

	if (Gestalt(gestaltFindFolderAttr, &resp) != noErr ||
	  !(resp & (1L << gestaltFindFolderPresent))) {
		ParamText("\pMac#IRC needs System 7 or later.", "\p", "\p",
		  "\p");
		StopAlert(129, NULL);
		return 0;
	}

	if (!LicenseAgreed())
		return 0;

	d = GetNewDialog(kDialogID, NULL, (WindowPtr)-1);
	if (!d)
		return 0;
	SetDialogDefaultItem(d, kInstallBtn);
	SetDialogCancelItem(d, kQuitBtn);
	BuildDiskMenu(d);
	Status(d, "\pChoose a disk, then click Install. Mac#IRC goes in a "
	  "macirc folder in the disk's Documents folder, with its Read Me "
	  "and License. An earlier copy there is updated.");
	ShowWindow(d);

	while (hit != kQuitBtn) {
		ModalDialog(NULL, &hit);
		if (hit == kInstallBtn)
			DoInstall(d);
		else if (hit == kRemoveBtn)
			DoRemove(d);
	}
	DisposeDialog(d);
	return 0;
}
