/* Mac#IRC Installer resources. Rez runs in the build folder (for $$read). */
#include "MacTypes.r"
#include "Dialogs.r"
#include "Controls.r"
#include "Menus.r"
#include "Processes.r"
#include "Finder.r"
#include "Icons.r"

resource 'DLOG' (128) {
    { 60, 60, 300, 500 },
    movableDBoxProc,
    invisible,
    noGoAway,
    0,
    128,
    "Mac#IRC 1.0.3 Installer",
    centerMainScreen
};

resource 'DITL' (128) {
    {
        /* 1 */ { 206, 340, 226, 420 }, Button { enabled, "Install" };
        /* 2 */ { 206, 250, 226, 330 }, Button { enabled, "Quit" };
        /* 3 */ { 206, 20, 226, 100 },  Button { enabled, "Remove" };
        /* 4 */ { 84, 20, 104, 420 },   Control { enabled, 128 };
        /* 5 */ { 116, 20, 196, 420 },  StaticText { disabled, "" };
        /* 6 */ { 14, 20, 46, 52 },     Icon { disabled, 128 };
        /* 7 */ { 14, 66, 34, 420 },    StaticText { disabled, "Mac#IRC 1.0.3" };
        /* 8 */ { 36, 66, 72, 420 },    StaticText { disabled, "An IRC client for the classic Mac, with secure connections." }
    }
};

/* popup CDEF: procID 1008 (popupMenuProc) + 1 (popupFixedWidth) */
resource 'CNTL' (128) {
    { 84, 20, 104, 420 }, 0, visible, 80, 128, 1009, 0, "Install on:"
};

resource 'MENU' (128) {
    128, textMenuProc, allEnabled, enabled, "Disks", { }
};

resource 'ALRT' (129) {
    { 40, 40, 140, 380 }, 129,
    { OK, visible, sound1; OK, visible, sound1; OK, visible, sound1; OK, visible, sound1 },
    alertPositionMainScreen
};
resource 'DITL' (129) {
    {
        { 70, 260, 90, 330 }, Button { enabled, "OK" };
        { 10, 60, 60, 330 },  StaticText { disabled, "^0" }
    }
};

/* the licenses (shown before installing, and installed as "License") and
   the Read Me, with Mac line endings (made by the build) */
data 'TEXT' (128, "License") { $$read("license.txt") };
data 'TEXT' (129, "Read Me") { $$read("readme.txt") };

/* the application's resource fork (its data fork is empty) */
data 'MIfk' (128, "Mac#IRC resource fork") { $$read("MacIRC.rsrc") };

#include "icons.r"

resource 'BNDL' (128) {
    'MIRi', 0,
    { 'ICN#', { 0, 128 }; 'FREF', { 0, 128 } }
};
resource 'FREF' (128) { 'APPL', 0, "" };
data 'MIRi' (0, "Owner resource") { $"17" "Mac#IRC 1.0.3 Installer" };

resource 'vers' (1) {
    0x01, 0x03, release, 0x00, verUS, "1.0.3",
    "1.0.3, Mac#IRC Installer"
};

resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground, doesActivateOnFGSwitch,
    backgroundAndForeground, dontGetFrontClicks, ignoreChildDiedEvents, is32BitCompatible,
    notHighLevelEventAware, onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
    reserved, reserved, reserved,
    1024 * 1024, 1024 * 1024
};
