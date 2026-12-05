/**********************************************************
 ** 
 ** The log of a test run
 ** 
 **********************************************************/

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/types.h>

#include <proto/dos.h>
#include <proto/intuition.h>

#include "Log.h"

STATIC BPTR LogFile = 0;

VOID Log_Open(CONST_STRPTR name)
{
	if (name && *name && !LogFile)
	{
		/* A shared lock, not MODE_NEWFILE's exclusive one: the log can be read while the program runs */
		
		if (LogFile = Open((STRPTR)name, MODE_READWRITE))
		{
			SetFileSize(LogFile, 0, OFFSET_BEGINNING);
			Seek(LogFile, 0, OFFSET_BEGINNING);
		}
	}
}

VOID Log_Close(VOID)
{
	if (LogFile)
	{
		Close(LogFile);
		LogFile = 0;
	}
}

VOID Log(CONST_STRPTR format, ...)
{
	UBYTE line[256];
	ULONG secs, micros;
	LONG  len;
	va_list args;
	
	if (!LogFile)
	{
		return;
	}
	
	/* The time of day, in seconds and milliseconds, to see the pace of the events */
	
	CurrentTime(&secs, &micros);
	
	len = sprintf(line, "%05lu.%03lu ", secs % 100000, micros / 1000);
	
	va_start(args, format);
	len += vsnprintf(line + len, sizeof(line) - len - 2, format, args);
	va_end(args);
	
	if (len > (LONG)sizeof(line) - 2)
		len = sizeof(line) - 2;
	
	line[len++] = '\n';
	
	Write(LogFile, line, len);
}
