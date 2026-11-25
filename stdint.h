/*
 * MacIRC: Wallops' stdint.h stood in for a C library that THINK C lacked.
 * Retro68's C library has the real ones; this adds what Wallops expects on
 * top: bool as the Toolbox's Boolean.
 */
#ifndef MACIRC_STDINT_H
#define MACIRC_STDINT_H

#include_next <stdint.h>
#ifndef MACIRC_HOST_TEST        /* the native tests use the plain C library */
#include <sys/types.h>
#include <limits.h>
#include <MacTypes.h>

#ifndef __cplusplus
typedef Boolean bool;
#endif
#endif

#endif
