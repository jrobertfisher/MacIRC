/* MacIRC resources that THINK C used to add itself. */
#include "Processes.r"

resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground,
    doesActivateOnFGSwitch, backgroundAndForeground, dontGetFrontClicks,
    ignoreChildDiedEvents, is32BitCompatible, notHighLevelEventAware,
    onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
    reserved, reserved, reserved,
    1536 * 1024, 1024 * 1024
};

#include "Dialogs.r"

/* MacIRC: certificate questions (irc.c). 300: a new server, Yes is the
   default. 301: the certificate changed, No is the default. */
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
