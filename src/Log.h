#ifndef LOG_H
#define LOG_H

#include <exec/types.h>

/* A log file for a test run (tool type LOG=<file>): one line per event, time-stamped, written at once.
   Nothing is written when no file was given. */

VOID Log_Open(CONST_STRPTR name);
VOID Log_Close(VOID);
VOID Log(CONST_STRPTR format, ...);

#endif /* LOG_H */
