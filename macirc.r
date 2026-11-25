/*
 * MacIRC resources. The menus and dialogs started as Wallops' (by joshua
 * stein, ISC license), here as readable Rez source. Icons and the About
 * picture are generated into icons.r by tools/make_icons.py.
 */
#include "Processes.r"
#include "Dialogs.r"
#include "Menus.r"
#include "Finder.r"
#include "MacTypes.r"

#define MACIRC_VERSION "1.0"

/* ---------------------------------------------------------------- menus */

resource 'MENU' (128) {
    128, textMenuProc, 0x7FFFFFFD, enabled, apple,
    {
        "About MacIRC...", noIcon, noKey, noMark, plain;
        "-", noIcon, noKey, noMark, plain
    }
};

resource 'MENU' (129) {
    129, textMenuProc, 0x7FFFFFFB, enabled, "File",
    {
        "Connect...", noIcon, "N", noMark, plain;
        "Settings...", noIcon, noKey, noMark, plain;
        "-", noIcon, noKey, noMark, plain;
        "Quit", noIcon, "Q", noMark, plain
    }
};

resource 'MENU' (130) {
    130, textMenuProc, allEnabled, enabled, "Edit",
    {
        "Cut", noIcon, "X", noMark, plain;
        "Copy", noIcon, "C", noMark, plain;
        "Paste", noIcon, "V", noMark, plain
    }
};

resource 'MENU' (131) {
    131, textMenuProc, allEnabled, enabled, "View",
    {
        "Previous Tab", noIcon, ",", noMark, plain;
        "Next Tab", noIcon, ".", noMark, plain;
        "Close Tab", noIcon, "W", noMark, plain;
        "Ignore", noIcon, hierarchicalMenu, "\0x84", plain
    }
};

resource 'MENU' (132) {
    132, textMenuProc, allEnabled, enabled, "Ignore",
    {
        "Joins", noIcon, noKey, noMark, plain;
        "Parts/Quits", noIcon, noKey, noMark, plain;
        "Nick Changes", noIcon, noKey, noMark, plain
    }
};

resource 'MENU' (133) {
    133, textMenuProc, 0x7FFFFFFD, enabled, "Window",
    {
        "Hide Windows", noIcon, "H", noMark, plain;
        "-", noIcon, noKey, noMark, plain
    }
};

resource 'MBAR' (128) { { 128; 129; 130; 131; 133 } };

/* ------------------------------------------------------------- dialogs */

/* warnings (util.c) */
resource 'ALRT' (128) {
    { 128, 128, 202, 372 }, 128,
    { OK, visible, sound1; OK, visible, sound1; OK, visible, sound1; OK, visible, sound1 },
    alertPositionMainScreen
};
resource 'DITL' (128) { {
    { 46, 173, 66, 231 }, Button { enabled, "OK" };
    { 9, 78, 43, 234 },   StaticText { disabled, "^0" }
} };

/* Connect: items 2-9 as in Wallops (settings.h), 18 = secure connection */
resource 'DLOG' (128, "CONNECT_DLOG") {
    { 52, 86, 296, 426 }, noGrowDocProc, invisible, goAway, 0, 129,
    "Connect", alertPositionMainScreen
};
resource 'DITL' (129, "CONNECT_DITL") { {
    { 215, 250, 235, 324 }, Button { enabled, "Connect" };
    { 10, 150, 26, 324 },   EditText { enabled, "" };
    { 35, 150, 51, 202 },   EditText { enabled, "6697" };
    { 60, 150, 76, 244 },   EditText { enabled, "" };
    { 85, 150, 101, 244 },  EditText { enabled, "" };
    { 110, 150, 126, 244 }, EditText { enabled, "" };
    { 135, 150, 151, 324 }, EditText { enabled, "" };
    { 160, 150, 178, 180 }, CheckBox { enabled, "" };
    { 185, 150, 201, 324 }, EditText { enabled, "" };
    { 10, 10, 26, 85 },     StaticText { disabled, "Server:" };
    { 35, 10, 51, 94 },     StaticText { disabled, "Server Port:" };
    { 60, 10, 76, 137 },    StaticText { disabled, "Server Password:" };
    { 85, 10, 101, 85 },    StaticText { disabled, "Nick:" };
    { 110, 10, 126, 85 },   StaticText { disabled, "Ident:" };
    { 135, 10, 151, 85 },   StaticText { disabled, "Real Name:" };
    { 160, 10, 176, 85 },   StaticText { disabled, "Hide MOTD:" };
    { 185, 10, 202, 114 },  StaticText { disabled, "Join Channel:" };
    { 34, 212, 52, 330 },   CheckBox { enabled, "Secure (TLS)" }
} };

/* About MacIRC, laid out like MacShell's: a click or a key closes it */
resource 'DLOG' (130, "ABOUT") {
    { 0, 0, 156, 560 }, movableDBoxProc, invisible, noGoAway, 0, 130,
    "About MacIRC", alertPositionMainScreen
};
resource 'DITL' (130, "ABOUT_DITL") { {
    { 14, 10, 142, 138 },   Picture { disabled, 128 };
    { 14, 156, 32, 550 },   StaticText { disabled, "MacIRC v" MACIRC_VERSION };
    { 34, 156, 52, 550 },   StaticText { disabled, "IRC client for MacOS 7+" };
    { 54, 156, 72, 550 },   StaticText { disabled, "https://www.github.com/jrobertfisher/MacIRC" }
} };

/* Settings */
resource 'DLOG' (129, "SETTINGS_DLOG") {
    { 60, 40, 422, 470 }, noGrowDocProc, invisible, goAway, 0, 131,
    "Settings", alertPositionMainScreen
};
/* items 1-12 match SETTINGS_*_ID in settings.h; 13 on are labels */
resource 'DITL' (131, "SETTINGS_DITL") { {
    { 332, 346, 352, 420 }, Button { enabled, "Save" };
    { 26, 20, 44, 300 },    CheckBox { enabled, "Open channels in tabs" };
    { 44, 20, 62, 300 },    CheckBox { enabled, "Show the Users window" };
    { 62, 20, 80, 300 },    CheckBox { enabled, "Show timestamps" };
    { 108, 20, 126, 300 },  CheckBox { enabled, "Connect at launch" };
    { 130, 192, 146, 418 }, EditText { enabled, "" };
    { 192, 192, 208, 418 }, EditText { enabled, "" };
    { 216, 192, 232, 418 }, EditText { enabled, "" };
    { 240, 192, 256, 418 }, EditText { enabled, "" };
    { 286, 20, 304, 190 },  CheckBox { enabled, "Play sounds" };
    { 286, 196, 304, 420 }, CheckBox { enabled, "Accept DCC files automatically" };
    { 304, 196, 322, 420 }, CheckBox { enabled, "Passive DCC (behind a router)" };
    { 8, 10, 24, 200 },     StaticText { disabled, "Windows" };
    { 90, 10, 106, 200 },   StaticText { disabled, "Connection" };
    { 130, 20, 146, 186 },  StaticText { disabled, "Commands after connecting:" };
    { 150, 192, 164, 418 }, StaticText { disabled, "Separate commands with ;" };
    { 172, 10, 188, 200 },  StaticText { disabled, "Messages" };
    { 192, 20, 208, 186 },  StaticText { disabled, "Quit message:" };
    { 216, 20, 232, 186 },  StaticText { disabled, "Away message:" };
    { 240, 20, 256, 186 },  StaticText { disabled, "Finger reply:" };
    { 266, 10, 282, 200 },  StaticText { disabled, "Sounds and DCC" }
} };

/* certificate questions (irc.c). 300: a new server, Yes is the default.
   301: the certificate changed, No is the default. */
resource 'ALRT' (300) {
    { 0, 0, 170, 420 }, 300,
    { OK, visible, silent; OK, visible, silent; OK, visible, silent; OK, visible, silent },
    alertPositionMainScreen
};
resource 'DITL' (300) { {
    { 136, 330, 156, 400 }, Button { enabled, "Yes" };
    { 136, 240, 156, 310 }, Button { enabled, "No" };
    { 12, 64, 126, 404 },   StaticText { disabled, "^0" };
    { 12, 16, 44, 48 },     Icon { disabled, 1 }
} };
resource 'ALRT' (301) {
    { 0, 0, 190, 420 }, 301,
    { OK, visible, silent; OK, visible, silent; OK, visible, silent; OK, visible, silent },
    alertPositionMainScreen
};
resource 'DITL' (301) { {
    { 156, 330, 176, 400 }, Button { enabled, "No" };
    { 156, 210, 176, 310 }, Button { enabled, "Connect Anyway" };
    { 12, 64, 146, 404 },   StaticText { disabled, "^0" };
    { 12, 16, 44, 48 },     Icon { disabled, 2 }
} };

/* --------------------------------------------- application information */

resource 'vers' (1) {
    0x01, 0x00, release, 0x00, verUS, MACIRC_VERSION,
    MACIRC_VERSION ", IRC client for MacOS 7+"
};

resource 'BNDL' (128) {
    'MIRC', 0, { 'ICN#', { 0, 128 }; 'FREF', { 0, 128 } }
};
resource 'FREF' (128) { 'APPL', 0, "" };
data 'MIRC' (0, "Owner resource") { $"0A" "MacIRC 1.0" };

resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground,
    doesActivateOnFGSwitch, backgroundAndForeground, dontGetFrontClicks,
    ignoreChildDiedEvents, is32BitCompatible, notHighLevelEventAware,
    onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
    reserved, reserved, reserved,
    1536 * 1024, 1024 * 1024
};

#include "icons.r"
