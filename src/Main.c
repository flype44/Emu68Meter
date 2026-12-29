/******************************************************************************
 *
 * Program:  Emu68Meter
 * Purpose:  CPU meter for PiStorm/Emu68 (68k and ARM MIPS, efficiency, chip
 *           temperature, voltage and clock), a MUI commodity
 * Author:   Philippe CARPENTIER
 * Target:   AmigaOS 3.x, MUI 3.8
 * Compiler: bebbo's m68k-amigaos-gcc 6.5
 *
 ******************************************************************************/

#include <stdio.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/exec.h>
#include <libraries/mui.h>
#include <resources/devicetree.h>

#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/muimaster.h>
#include <proto/devicetree.h>

#include "Emu68Meter.h"
#include "Gui.h"
#include "Log.h"
#include "MailBox.h"
#include "Ppc.h"
#include "Reader.h"
#include "Thermal.h"
#include "Prefs.h"
#include "Stats.h"

/******************************************************************************
 *
 * Globals
 *
 ******************************************************************************/

APTR DeviceTreeBase = NULL;

const char verstring[] = APP_VERSTRING;

/* muimaster.library 19 is MUI 3.8 */

struct Library * MUIMasterBase = NULL;

/* The stack. A MUI program needs 64 KB at least, the settings window of MUI most of all: it runs on the stack of the
   program. The program asks for it in two ways: the stack cookie (AmigaOS 3.2, dos.library 47: the shell and Workbench
   give the program at least that much, whatever the icon or the Stack command say) and the Stack of its icon. libnix has
   no __stack of its own to count on. If less is left when main() looks (an older AmigaOS, no icon, a small shell stack),
   it says so on the shell and in the log, and goes on. */

#define STACK_MIN (65536)

/* what the start-up of the program has used of its stack by the time main() looks: a stack of exactly 64 KB is enough */

#define STACK_SLACK (512)

const char StackCookie[] = "$STACK:65536";  /* keep in step with STACK_MIN */

STATIC ULONG StackTotal = 0;
STATIC ULONG StackFree  = 0;

STATIC struct Stats Stats;
STATIC struct Gui   Gui;

/******************************************************************************
 *
 * main()
 *
 ******************************************************************************/

STATIC int Run(int argc, char ** argv)
{
	int  result = RETURN_FAIL;
	LONG popup = DEFAULT_POPUP, priority = DEFAULT_PRIORITY, delay = -1, dry = 0;
	CONST_STRPTR * ttypes;
	CONST_STRPTR logName = NULL;
	BOOL ready = FALSE;
	ULONG period;
	struct Prefs prefs;

	/* The tool types, or the arguments of the shell: CX_POPUP, CX_PRIORITY, DELAY,
	   and for a test: DRYRUN (invented values, no Emu68 needed), LOG (a log file) */

	if (ttypes = (CONST_STRPTR *)ArgArrayInit(argc, (CONST_STRPTR *)argv))
	{
		popup    = ArgInt(ttypes, (CONST_STRPTR)"CX_POPUP",    DEFAULT_POPUP);
		priority = ArgInt(ttypes, (CONST_STRPTR)"CX_PRIORITY", DEFAULT_PRIORITY);
		delay    = ArgInt(ttypes, (CONST_STRPTR)"DELAY",       -1);
		dry      = ArgInt(ttypes, (CONST_STRPTR)"DRYRUN",      0);
		logName  = ArgString(ttypes, (CONST_STRPTR)"LOG",      NULL);

		/* The name is copied: ArgArrayDone() frees what ArgString() pointed into */

		if (logName)
		{
			STATIC UBYTE nameCopy[256];

			strncpy(nameCopy, logName, sizeof(nameCopy) - 1);
			logName = nameCopy;
		}

		ArgArrayDone();
	}

	if (priority < -127) priority = -127;
	if (priority >  127) priority =  127;
	if (delay >= 0 && delay < 1)  delay = 1;
	if (delay > 1200)             delay = 1200;

	Log_Open(logName);

	if (!(MUIMasterBase = OpenLibrary((STRPTR)MUIMASTER_NAME, 19)))
	{
		fputs("Emu68Meter: cannot open " MUIMASTER_NAME " (MUI 3.8 is needed)\n", stderr);
		Log("cannot open muimaster.library 19");
		Log_Close();
		return (RETURN_FAIL);
	}

	Log("%s", verstring + 6);
	Log("stack: %lu bytes, %lu free when the program started", StackTotal, StackFree);
	Log("muimaster.library %ld.%ld, dry run %ld, popup %ld, priority %ld, DELAY %ld (-1: none given)",
		(LONG)MUIMasterBase->lib_Version, (LONG)MUIMasterBase->lib_Revision, dry, popup, priority, delay);

	if (dry)
	{
		/* No Emu68 here: no device tree, no mailbox, no counters, and the settings file of the user is left alone */

		ready = TRUE;
		Prefs_Defaults(&prefs);
	}
	else if (!(DeviceTreeBase = (APTR)OpenResource((STRPTR)DEVICETREENAME)))
	{
		fputs("Emu68Meter: cannot open " DEVICETREENAME "\n", stderr);
		Log("cannot open " DEVICETREENAME);
	}
	else
	{
		/* Without mailbox.resource the meter still runs: what only the VideoCore knows stays "?" */

		Log(mbox_init() ? "mailbox: through mailbox.resource" : "mailbox: no mailbox.resource, nothing asked of the VideoCore");
		Log(thermal_init() ? "temperature: read from the sensor" : "temperature: asked to the mailbox");

		ready = TRUE;
		Prefs_Load(&prefs);
	}

	if (ready)
	{
		/* The refresh: the tool type if it was given, else the one the user saved in the menu, else 250 ms */

		if (delay >= 0)
			period = (ULONG)delay * 50;
		else if (prefs.Period)
			period = prefs.Period;
		else
			period = DEFAULT_DELAY * 50;

		Stats_Init(&Stats, dry != 0);
		Stats_Update(&Stats);

		if (!dry)
		{
			Stats.HasPpc = Ppc_Start();
			Log(Stats.HasPpc ? "PowerPC: powerpc.library, reader started" : "PowerPC: no powerpc.library");
		}

		if (!dry)
			Log(Reader_Start(&Stats) ? "reader: started" : "reader: no process, nothing asked of the VideoCore");

		Log("settings: mode %ld, position %s %ld,%ld, refresh %lu ms", prefs.Mode, prefs.HasPosition ? "saved" : "none",
			prefs.Left, prefs.Top, period);

		if (Gui_Create(&Gui, &Stats, &prefs, priority, period, popup == 0))
		{
			Log("application ready, loop starts");

			Gui_Run(&Gui);
			Gui_Destroy(&Gui);

			Log("application closed");

			result = RETURN_OK;
		}
		else
		{
			fputs("Emu68Meter: cannot open the window (is it already running?)\n", stderr);
			Log("cannot create the application or its window");
		}

		if (!dry)
		{
			Reader_Stop();
			Ppc_Stop();

			if (mbox_failed())
			{
				fputs("Emu68Meter: the VideoCore did not answer mailbox.resource.\n", stderr);
				Log("the VideoCore did not answer mailbox.resource");

				if (result < RETURN_ERROR)
					result = RETURN_ERROR;
			}

			mbox_exit();
		}
	}

	CloseLibrary(MUIMasterBase);

	Log("end, rc %ld", (LONG)result);
	Log_Close();

	return (result);
}

/******************************************************************************
 *
 * main()
 *
 ******************************************************************************/

int main(int argc, char ** argv)
{
	struct Task * me = FindTask(NULL);
	
	StackTotal = (ULONG)me->tc_SPUpper - (ULONG)me->tc_SPLower;
	StackFree  = (ULONG)&me - (ULONG)me->tc_SPLower;
	
	if (StackFree + STACK_SLACK < STACK_MIN)
	{
		fprintf(stderr, "Emu68Meter: the stack is %lu bytes, a MUI program needs %lu (the settings window of MUI most of all):\n"
			"give the icon a Stack of %lu, or type \"Stack %lu\" before starting it.\n",
			StackTotal, (ULONG)STACK_MIN, (ULONG)STACK_MIN, (ULONG)STACK_MIN);
	}
	
	return (Run(argc, argv));
}
