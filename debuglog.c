#ifdef MACIRC_DEBUG
#include <stdio.h>
#include <stdarg.h>
#include "debuglog.h"

void dlog(const char *fmt, ...)
{
	FILE *f = fopen("Mac#IRC Debug Log", "a");
	va_list ap;
	if (!f) return;
	fprintf(f, "%lu ", (unsigned long)TickCount());
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fclose(f);
}
#endif
