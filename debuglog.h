/* MacIRC: a simple debug log ("MacIRC Debug Log" next to the application),
   for testing without a screen. Off unless MACIRC_DEBUG is defined. */
#ifndef MACIRC_DEBUGLOG_H
#define MACIRC_DEBUGLOG_H
#ifdef MACIRC_DEBUG
void dlog(const char *fmt, ...);
#else
#define dlog(...) ((void)0)
#endif
#endif
