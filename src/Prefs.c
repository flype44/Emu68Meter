/**********************************************************
 **
 ** The settings file: ENV:Emu68Meter.prefs / ENVARC:Emu68Meter.prefs
 **
 ** A text file, one KEY=VALUE per line (the position of the window is MUI's: its window id and the snapshot):
 **   MODE=2        0 window with borders, 1 backdrop window, 2 borderless window
 **   REFRESH=500   refresh period, in milliseconds
 **
 **********************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/types.h>

#include <proto/dos.h>

#include "Prefs.h"

#define PREFS_ENV    "ENV:Emu68Meter.prefs"
#define PREFS_ENVARC "ENVARC:Emu68Meter.prefs"

#define PREFS_SIZE   (512)

VOID Prefs_Defaults(struct Prefs * prefs)
{
	prefs->Mode        = MODE_WINDOW;
	prefs->HasPosition = FALSE;
	prefs->Left        = 0;
	prefs->Top         = 0;
	prefs->Period      = 0;
}

/* The text of the file into the settings: unknown keys and bad values are ignored */

STATIC VOID Parse(struct Prefs * prefs, STRPTR text)
{
	STRPTR line = text, next;

	while (line && *line)
	{
		STRPTR eq;

		if (next = strchr(line, '\n'))
			*next++ = 0;

		if (eq = strchr(line, '='))
		{
			LONG value = strtol(eq + 1, NULL, 10);

			*eq = 0;

			if (!stricmp(line, "MODE") && value >= 0 && value < MODE_COUNT)
			{
				prefs->Mode = value;
			}
			else if (!stricmp(line, "REFRESH") && value >= 50 && value <= 60000)
			{
				prefs->Period = value;
			}
		}

		line = next;
	}
}

STATIC BOOL ReadFile(STRPTR name, STRPTR buffer)
{
	BPTR file;
	LONG len = -1;

	if (file = Open(name, MODE_OLDFILE))
	{
		len = Read(file, buffer, PREFS_SIZE - 1);
		Close(file);
	}

	if (len < 0)
	{
		return (FALSE);
	}

	buffer[len] = 0;

	return (TRUE);
}

VOID Prefs_Load(struct Prefs * prefs)
{
	STATIC UBYTE buffer[PREFS_SIZE];

	Prefs_Defaults(prefs);

	if (ReadFile(PREFS_ENV, buffer) || ReadFile(PREFS_ENVARC, buffer))
	{
		Parse(prefs, buffer);
	}
}

STATIC BOOL WriteFile(STRPTR name, STRPTR text, LONG len)
{
	BPTR file;
	BOOL ok = FALSE;

	if (file = Open(name, MODE_NEWFILE))
	{
		ok = (Write(file, text, len) == len);
		Close(file);
	}

	return (ok);
}

BOOL Prefs_Save(const struct Prefs * prefs)
{
	UBYTE text[128];
	LONG  len;
	BOOL  env, envarc;

	len = sprintf(text, "MODE=%ld\n", prefs->Mode);

	if (prefs->Period)
	{
		len += sprintf(text + len, "REFRESH=%lu\n", prefs->Period);
	}
	

	env    = WriteFile(PREFS_ENV,    text, len);
	envarc = WriteFile(PREFS_ENVARC, text, len);

	return (env && envarc);
}
