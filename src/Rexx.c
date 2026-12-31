/**********************************************************
 **
 ** The ARexx commands (see Rexx.h)
 **
 ** MUI runs the port. A command that changes the window does
 ** not do it in its hook: it asks the main loop, which does it
 ** where MUI expects windows to be opened and closed.
 **
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <exec/exec.h>
#include <intuition/intuition.h>
#include <libraries/mui.h>
#include <utility/hooks.h>

#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/muimaster.h>

#include <SDI_compiler.h>

#include "Emu68Meter.h"
#include "Gui.h"
#include "Meter.h"
#include "Rexx.h"

extern struct Library * MUIMasterBase;

/* One application exists per process */

STATIC struct Gui * RexxGui = NULL;

STATIC UBYTE RexxResult[768];

STATIC ULONG ASM RexxStatus(REG(a0, struct Hook * hook), REG(a2, Object * app), REG(a1, ULONG * params))
{
	struct Window * w = NULL;
	LONG menuMode = -1, menuRate = -1;
	ULONG exchangeActive = TRUE;
	ULONG i, checked;
	
	(void)hook;
	(void)params;

	if (RexxGui->Window)
	{
		get(RexxGui->Window, MUIA_Window_Window, &w);
	}

	get(app, MUIA_Application_Active, &exchangeActive);

	/* The radio items that are checked in the menu: they must say the mode and the rate in use */
	
	for (i = 0; i < MODE_COUNT; i++)
	{
		checked = FALSE;
		get(RexxGui->MnMode[i], MUIA_Menuitem_Checked, &checked);
		
		if (checked)
			menuMode = i;
	}
	
	for (i = 0; i < RATE_COUNT; i++)
	{
		checked = FALSE;
		get(RexxGui->MnRate[i], MUIA_Menuitem_Checked, &checked);
		
		if (checked)
			menuRate = i;
	}
	
	sprintf(RexxResult,
		"version=%s dry=%ld mode=%ld mui=%ld.%ld rtg=%ld depth=%lu picture=%lux%lu "
		"window=%ld,%ld,%ldx%ld picture_at=%ld,%ld rect=%ldx%ld gadgets=%ld "
		"setups=%lu cleanups=%lu ticks=%lu draws=%lu pens=%ld font=%s history=%lu period=%lu menumode=%ld menurate=%ld active=%ld timer=%ld "
		"temp=%lu mips68k=%lu mipsppc=%lu ppc=%ld",
		APP_VERSION, (LONG)RexxGui->Stats->Dry, RexxGui->Prefs.Mode,
		(LONG)MUIMasterBase->lib_Version, (LONG)MUIMasterBase->lib_Revision,
		(LONG)MeterInfo.Rtg, MeterInfo.Depth, MeterInfo.PictureWidth, MeterInfo.PictureHeight,
		w ? (LONG)w->LeftEdge : -1L, w ? (LONG)w->TopEdge : -1L, w ? (LONG)w->Width : -1L, w ? (LONG)w->Height : -1L,
		MeterInfo.Left, MeterInfo.Top, MeterInfo.Width, MeterInfo.Height, (LONG)MeterInfo.Gadgets,
		MeterInfo.Setups, MeterInfo.Cleanups, MeterInfo.Ticks, MeterInfo.Draws, MeterInfo.Pens,
		MeterInfo.Font, RexxGui->Stats->HistoryCount, MeterInfo.Period, menuMode, menuRate, (LONG)exchangeActive, (LONG)MeterInfo.Timer,
		RexxGui->Stats->TemperatureTenths, RexxGui->Stats->Mips68k, RexxGui->Stats->MipsPpc, (LONG)RexxGui->Stats->HasPpc);

	set(app, MUIA_Application_RexxString, (ULONG)RexxResult);

	return (0);
}

STATIC ULONG ASM RexxMode(REG(a0, struct Hook * hook), REG(a2, Object * app), REG(a1, ULONG * params))
{
	LONG mode = params && params[0] ? *(LONG *)params[0] : -1;

	(void)hook;

	if (mode < 0 || mode >= MODE_COUNT)
	{
		return (10);
	}

	DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 2, MUIM_Application_ReturnID, MID_MODE + mode);

	return (0);
}

STATIC ULONG ASM RexxRate(REG(a0, struct Hook * hook), REG(a2, Object * app), REG(a1, ULONG * params))
{
	LONG index = params && params[0] ? *(LONG *)params[0] : -1;
	
	(void)hook;
	
	if (index < 0 || index >= RATE_COUNT)
	{
		return (10);
	}
	
	DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 2, MUIM_Application_ReturnID, MID_RATE + index);
	
	return (0);
}

STATIC struct Hook StatusHook;
STATIC struct Hook ModeHook;
STATIC struct Hook RateHook;

STATIC struct MUI_Command Commands[] =
{
	{ "STATUS",   NULL,           0,            &StatusHook, { 0, 0, 0, 0, 0 } },
	{ "MODE",     "MODE/N/A",     1,            &ModeHook,   { 0, 0, 0, 0, 0 } },
	{ "RATE",     "RATE/N/A",     1,            &RateHook,   { 0, 0, 0, 0, 0 } },
	{ "RESET",    MC_TEMPLATE_ID, MID_RESET,    NULL,        { 0, 0, 0, 0, 0 } },
	{ "ABOUT",    MC_TEMPLATE_ID, MID_ABOUT,    NULL,        { 0, 0, 0, 0, 0 } },
	{ "SNAPSHOT", MC_TEMPLATE_ID, MID_SNAPSHOT, NULL,        { 0, 0, 0, 0, 0 } },
	{ NULL,       NULL,           0,            NULL,        { 0, 0, 0, 0, 0 } }
};

struct MUI_Command * Rexx_Commands(struct Gui * gui)
{
	RexxGui = gui;

	StatusHook.h_Entry = (HOOKFUNC)RexxStatus;
	ModeHook.h_Entry   = (HOOKFUNC)RexxMode;
	RateHook.h_Entry   = (HOOKFUNC)RexxRate;

	return (Commands);
}
