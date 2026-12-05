/**********************************************************
 **
 ** The application: menus, window, About, main loop
 **
 ** The window is made again when its mode changes: the
 ** attributes of its borders are given at creation only
 ** (MUI 3.8, [I..]). The meter keeps what it shows in a
 ** Stats of the program, so nothing is lost with it.
 **
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/exec.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <libraries/mui.h>

#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>

#include "Emu68Meter.h"
#include "Gui.h"
#include "Log.h"
#include "Meter.h"
#include "Rexx.h"

/* The id of the window: MUI keeps its position and size under it (MUI's mui.h has no MAKE_ID) */

#define MAKE_ID(a, b, c, d) ((ULONG)(a) << 24 | (ULONG)(b) << 16 | (ULONG)(c) << 8 | (ULONG)(d))

/**********************************************************
 **
 ** Menus
 **
 **********************************************************/

STATIC Object * MenuTitle(CONST_STRPTR title, CONST_STRPTR key)
{
	return (MenuitemObject,
		MUIA_Menuitem_Title,    title,
		MUIA_Menuitem_Shortcut, key,
	End);
}

STATIC Object * MenuBar(VOID)
{
	return (MUI_MakeObject(MUIO_Menuitem, NM_BARLABEL, 0, 0, 0));
}

/* One entry of a group of radio entries: 'exclude' is the other entries of the group */

STATIC Object * MenuRadio(CONST_STRPTR title, BOOL checked, ULONG exclude)
{
	return (MenuitemObject,
		MUIA_Menuitem_Title,   title,
		MUIA_Menuitem_Checkit, TRUE,
		MUIA_Menuitem_Checked, checked,
		MUIA_Menuitem_Exclude, exclude,
	End);
}

/* The refresh rates. Emu68's counters are read in supervisor state and the picture is copied into the window at every
   refresh: 10 times a second is the most that is worth it, and one picture every 5 seconds is the least that still
   moves. The VideoCore (temperature, voltage, clock) is asked once a second whatever the rate (Stats.c). */

STATIC const ULONG RateMs[RATE_COUNT] = { 100, 250, 500, 1000, 2000, 5000 };

STATIC const char * const RateTitles[RATE_COUNT] = {
	"10 per second",
	"4 per second",
	"2 per second",
	"1 per second",
	"Every 2 seconds",
	"Every 5 seconds" };

STATIC Object * MakeMenustrip(struct Gui * gui)
{
	STATIC const char * const modeTitles[MODE_COUNT] = {
		"Window with borders",
		"Backdrop window",
		"Borderless window" };

	Object * project, * meter, * wmode, * rate, * settings;
	ULONG i;

	gui->MnAbout    = MenuTitle("About...",     "?");
	gui->MnAboutMUI = MenuTitle("About MUI...", NULL);
	gui->MnHide     = MenuTitle("Hide",         "H");
	gui->MnQuit     = MenuTitle("Quit",         "Q");

	project = MenuitemObject,
		MUIA_Menuitem_Title, "Project",
		MUIA_Family_Child, gui->MnAbout,
		MUIA_Family_Child, gui->MnAboutMUI,
		MUIA_Family_Child, MenuBar(),
		MUIA_Family_Child, gui->MnHide,
		MUIA_Family_Child, MenuBar(),
		MUIA_Family_Child, gui->MnQuit,
	End;

	gui->MnReset = MenuTitle("Reset maxima", "R");

	meter = MenuitemObject,
		MUIA_Menuitem_Title, "Meter",
		MUIA_Family_Child, gui->MnReset,
	End;

	/* Settings: how the window looks, how often it is refreshed, MUI's own, and at the bottom what saves them all */

	wmode = MenuitemObject,
		MUIA_Menuitem_Title, "Window mode",
	End;

	for (i = 0; i < MODE_COUNT; i++)
	{
		gui->MnMode[i] = MenuRadio(modeTitles[i], (LONG)i == gui->Prefs.Mode, ((1UL << MODE_COUNT) - 1) & ~(1UL << i));
		DoMethod(wmode, OM_ADDMEMBER, gui->MnMode[i]);
	}

	rate = MenuitemObject,
		MUIA_Menuitem_Title, "Refresh rate",
	End;

	for (i = 0; i < RATE_COUNT; i++)
	{
		gui->MnRate[i] = MenuRadio(RateTitles[i], gui->Period == RateMs[i], ((1UL << RATE_COUNT) - 1) & ~(1UL << i));
		DoMethod(rate, OM_ADDMEMBER, gui->MnRate[i]);
	}

	gui->MnMUI      = MenuTitle("MUI...",             "M");
	gui->MnSnapshot = MenuTitle("Snapshot settings",  "S");

	settings = MenuitemObject,
		MUIA_Menuitem_Title, "Settings",
		MUIA_Family_Child, wmode,
		MUIA_Family_Child, rate,
		MUIA_Family_Child, MenuBar(),
		MUIA_Family_Child, gui->MnMUI,
		MUIA_Family_Child, MenuBar(),
		MUIA_Family_Child, gui->MnSnapshot,
	End;

	return (MenustripObject,
		MUIA_Family_Child, project,
		MUIA_Family_Child, meter,
		MUIA_Family_Child, settings,
	End);
}

/**********************************************************
 **
 ** The window of the meter
 **
 **********************************************************/

/* The position of the window on its screen, kept for the next one and for the snapshot */

STATIC VOID RememberPosition(struct Gui * gui)
{
	struct Window * w = NULL;

	if (gui->Window)
	{
		get(gui->Window, MUIA_Window_Window, &w);

		if (w)
		{
			gui->Prefs.Left        = w->LeftEdge;
			gui->Prefs.Top         = w->TopEdge;
			gui->Prefs.HasPosition = TRUE;
		}
	}
}

STATIC BOOL OpenMeterWindow(struct Gui * gui)
{
	BOOL bordered = (gui->Prefs.Mode == MODE_WINDOW);
	LONG left = MUIV_Window_LeftEdge_Centered;
	LONG top  = MUIV_Window_TopEdge_Centered;
	ULONG isOpen;

	if (gui->Prefs.HasPosition)
	{
		left = gui->Prefs.Left;
		top  = gui->Prefs.Top;
	}

	/* With a window id MUI remembers the position and the size (its snapshot gadget in the title bar, if the user asked for it
	   in the MUI settings, and Snapshot settings below): it overrides the position given here, which only serves the first time
	   and a change of mode before any snapshot */

	if (!(gui->Meter = Meter_New(gui->Stats, gui->Prefs.Mode, gui->Period)))
	{
		return (FALSE);
	}
	
	gui->Window = WindowObject,
		MUIA_Window_ID,          MAKE_ID('E', 'M', 'E', 'T'),
		MUIA_Window_Title,       bordered ? (ULONG)APP_NAME : (ULONG)NULL,
		MUIA_Window_ScreenTitle, (ULONG)APP_TITLE,
		MUIA_Window_Borderless,  !bordered,
		MUIA_Window_Backdrop,    gui->Prefs.Mode == MODE_BACKDROP,
		MUIA_Window_CloseGadget, bordered,
		MUIA_Window_DepthGadget, bordered,
		MUIA_Window_DragBar,     bordered,
		MUIA_Window_SizeGadget,  FALSE,
		MUIA_Window_LeftEdge,    left,
		MUIA_Window_TopEdge,     top,
		WindowContents, VGroup,
			MUIA_Group_Spacing, 0,
			MUIA_InnerLeft,     0,
			MUIA_InnerRight,    0,
			MUIA_InnerTop,      0,
			MUIA_InnerBottom,   0,
			Child, gui->Meter,
		End,
	End;

	if (!gui->Window)
	{
		return (FALSE);
	}

	DoMethod(gui->Window, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
		gui->App, 2, MUIM_Application_ReturnID, MID_QUIT);

	DoMethod(gui->App, OM_ADDMEMBER, gui->Window);

	set(gui->Window, MUIA_Window_Open, TRUE);

	isOpen = FALSE;
	get(gui->Window, MUIA_Window_Open, &isOpen);

	Log("window opened by MUI: %s (mode %ld, wanted at %ld,%ld)", isOpen ? "yes" : "NO", gui->Prefs.Mode, left, top);

	return (TRUE);
}

STATIC VOID CloseMeterWindow(struct Gui * gui)
{
	if (gui->Window)
	{
		set(gui->Window, MUIA_Window_Open, FALSE);
		DoMethod(gui->App, OM_REMMEMBER, gui->Window);
		MUI_DisposeObject(gui->Window);
		gui->Window = NULL;
		gui->Meter  = NULL;
	}
}

/* The radio items follow the mode and the rate in use, whoever changed them (the menu, ARexx, the settings file) */

STATIC VOID SyncMenus(struct Gui * gui)
{
	ULONG i, checked;
	
	for (i = 0; i < MODE_COUNT; i++)
	{
		checked = FALSE;
		get(gui->MnMode[i], MUIA_Menuitem_Checked, &checked);
		
		if ((LONG)i == gui->Prefs.Mode && !checked)
			set(gui->MnMode[i], MUIA_Menuitem_Checked, TRUE);
	}
	
	for (i = 0; i < RATE_COUNT; i++)
	{
		checked = FALSE;
		get(gui->MnRate[i], MUIA_Menuitem_Checked, &checked);
		
		if (gui->Period == RateMs[i] && !checked)
			set(gui->MnRate[i], MUIA_Menuitem_Checked, TRUE);
	}
}

STATIC VOID ChangeMode(struct Gui * gui, LONG mode)
{
	if (mode == gui->Prefs.Mode || mode < 0 || mode >= MODE_COUNT)
	{
		return;
	}

	RememberPosition(gui);
	CloseMeterWindow(gui);

	gui->Prefs.Mode = mode;
	
	Log("mode %ld, the window is made again at %ld,%ld", mode, gui->Prefs.Left, gui->Prefs.Top);

	OpenMeterWindow(gui);
	SyncMenus(gui);
}

/**********************************************************
 **
 ** About
 **
 **********************************************************/

STATIC Object * MakeAbout(struct Gui * gui)
{
	gui->AboutOk = TextObject,
		ButtonFrame,
		MUIA_Background,    MUII_ButtonBack,
		MUIA_Font,          MUIV_Font_Button,
		MUIA_Text_Contents, "Ok",
		MUIA_Text_PreParse, "\033c",
		MUIA_Text_HiChar,   (ULONG)'o',
		MUIA_ControlChar,   (ULONG)'o',
		MUIA_InputMode,     MUIV_InputMode_RelVerify,
		MUIA_FixWidthTxt,   "   Ok   ",
	End;

	/* Laid out like the About of the system: the pattern of the requesters around a recessed text box.
	   The pattern is the fixed MUII_SHINEBACK (MUII_RequesterBack follows the user's MUI preferences). */

	return (WindowObject,
		MUIA_Window_Title,      "About " APP_NAME,
		MUIA_Window_LeftEdge,   MUIV_Window_LeftEdge_Centered,
		MUIA_Window_TopEdge,    MUIV_Window_TopEdge_Centered,
		WindowContents, VGroup,
			MUIA_Background,    MUII_SHINEBACK,
			MUIA_InnerLeft,     14,
			MUIA_InnerRight,    14,
			MUIA_InnerTop,      12,
			MUIA_InnerBottom,   12,
			Child, TextObject,
				TextFrame,
				MUIA_Background,    MUII_TextBack,
				MUIA_InnerLeft,     24,
				MUIA_InnerRight,    24,
				MUIA_InnerTop,      12,
				MUIA_InnerBottom,   12,
				MUIA_Text_Contents,
					"\033c\033b" APP_NAME " " APP_VERSION "\033n\n"
					"\n"
					"CPU meter for PiStorm / Emu68\n"
					"\n"
					"\251 2023-2026 " APP_AUTHOR "\n"
					"Mozilla Public License 2.0\n"
					"\n"
					"Built with m68k-amigaos-gcc 6.5",
			End,
			Child, VSpace(4),
			Child, HGroup,
				Child, HSpace(0),
				Child, gui->AboutOk,
				Child, HSpace(0),
			End,
		End,
	End);
}

/**********************************************************
 **
 ** Gui_Create() / Gui_Destroy()
 **
 **********************************************************/

BOOL Gui_Create(struct Gui * gui, struct Stats * stats, const struct Prefs * prefs, LONG priority, ULONG period, BOOL iconified)
{
	Object * menustrip;
	ULONG i;

	memset(gui, 0, sizeof(struct Gui));

	gui->Stats  = stats;
	gui->Prefs  = *prefs;
	gui->Period = period;

	if (!Meter_InitClass())
	{
		return (FALSE);
	}

	menustrip = MakeMenustrip(gui);
	gui->AboutWindow = MakeAbout(gui);

	gui->App = ApplicationObject,
		MUIA_Application_Author,      (ULONG)APP_AUTHOR,
		MUIA_Application_Base,        (ULONG)"EMU68METER",
		MUIA_Application_Title,       (ULONG)APP_NAME,
		MUIA_Application_Version,     (ULONG)APP_VERSTRING,
		MUIA_Application_Copyright,   (ULONG)("\251 2023-2026 " APP_AUTHOR),
		MUIA_Application_Description, (ULONG)APP_DESCR,
		MUIA_Application_SingleTask,  TRUE,
		MUIA_Application_BrokerPri,   priority,
		MUIA_Application_Menustrip,   menustrip,
		MUIA_Application_Commands,    (ULONG)Rexx_Commands(gui),
		SubWindow, gui->AboutWindow,
	End;

	if (!gui->App)
	{
		/* The menus and the About window were not taken by an application: they are ours to free */

		if (gui->AboutWindow)
			MUI_DisposeObject(gui->AboutWindow);

		MUI_DisposeObject(menustrip);
		Meter_FreeClass();

		return (FALSE);
	}

	/* The menus */

	DoMethod(gui->MnAbout,    MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_ReturnID, MID_ABOUT);
	DoMethod(gui->MnAboutMUI, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_AboutMUI, 0);
	DoMethod(gui->MnHide,     MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_ReturnID, MID_HIDE);
	DoMethod(gui->MnQuit,     MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_ReturnID, MID_QUIT);
	DoMethod(gui->MnReset,    MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_ReturnID, MID_RESET);
	DoMethod(gui->MnSnapshot, MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_ReturnID, MID_SNAPSHOT);
	DoMethod(gui->MnMUI,      MUIM_Notify, MUIA_Menuitem_Trigger, MUIV_EveryTime, gui->App, 2, MUIM_Application_OpenConfigWindow, 0);

	/* A radio entry is notified when it becomes checked (MUIV_EveryTime was not delivered for check marks of a menu) */

	for (i = 0; i < MODE_COUNT; i++)
	{
		DoMethod(gui->MnMode[i], MUIM_Notify, MUIA_Menuitem_Checked, TRUE,
			gui->App, 2, MUIM_Application_ReturnID, MID_MODE + i);
	}

	for (i = 0; i < RATE_COUNT; i++)
	{
		DoMethod(gui->MnRate[i], MUIM_Notify, MUIA_Menuitem_Checked, TRUE,
			gui->App, 2, MUIM_Application_ReturnID, MID_RATE + i);
	}
	
	/* Exchange: Active / Inactive. MUI leaves it to the program (MUIA_Application_Active): inactive, the meter reads and draws nothing */

	DoMethod(gui->App, MUIM_Notify, MUIA_Application_Active, MUIV_EveryTime,
		gui->App, 2, MUIM_Application_ReturnID, MID_ACTIVE);

	/* The About window */

	DoMethod(gui->AboutOk, MUIM_Notify, MUIA_Pressed, FALSE,
		gui->AboutWindow, 3, MUIM_Set, MUIA_Window_Open, FALSE);
	DoMethod(gui->AboutWindow, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
		gui->AboutWindow, 3, MUIM_Set, MUIA_Window_Open, FALSE);

	/* Hidden from the start (CX_POPUP=0): iconified first, so the window is not opened to be closed at once */
	
	if (iconified)
	{
		set(gui->App, MUIA_Application_Iconified, TRUE);
	}
	
	if (!OpenMeterWindow(gui))
	{
		Gui_Destroy(gui);
		return (FALSE);
	}

	return (TRUE);
}

VOID Gui_Destroy(struct Gui * gui)
{
	if (gui->App)
	{
		/* The window first, then the application that owns the rest (menus, About) */

		CloseMeterWindow(gui);

		MUI_DisposeObject(gui->App);
		gui->App = NULL;
	}

	Meter_FreeClass();
}

/**********************************************************
 **
 ** Gui_Run()
 **
 **********************************************************/

VOID Gui_Run(struct Gui * gui)
{
	ULONG sigs = 0, id;
	BOOL  running = TRUE;

	while (running)
	{
		id = DoMethod(gui->App, MUIM_Application_NewInput, (ULONG)&sigs);

		switch (id)
		{
		case MUIV_Application_ReturnID_Quit:
		case MID_QUIT:
			running = FALSE;
			break;

		case MID_HIDE:
			set(gui->App, MUIA_Application_Iconified, TRUE);
			break;

		case MID_ABOUT:
			set(gui->AboutWindow, MUIA_Window_Open, TRUE);
			break;

		case MID_ACTIVE:
			{
				ULONG active = TRUE;

				get(gui->App, MUIA_Application_Active, &active);

				if (gui->Meter)
				{
					set(gui->Meter, MUIA_Meter_Active, active);
				}
			}
			break;

		case MID_RESET:
			Stats_ResetMax(gui->Stats);
			break;

		case MID_SNAPSHOT:
			RememberPosition(gui);

			/* The position and the size: MUI's own snapshot (the window id), saved as the gadget of the title bar does */

			if (gui->Window)
			{
				DoMethod(gui->Window, MUIM_Window_Snapshot, 1);
				DoMethod(gui->App, MUIM_Application_Save, (ULONG)MUIV_Application_Save_ENV);
				DoMethod(gui->App, MUIM_Application_Save, (ULONG)MUIV_Application_Save_ENVARC);
				Log("snapshot: window %ld,%ld snapshotted by MUI and saved to ENV:mui and ENVARC:mui", gui->Prefs.Left, gui->Prefs.Top);
			}

			if (gui->Stats->Dry)
			{
				Log("snapshot: the settings file is not written in a dry run (mode %ld, refresh %lu ms)", gui->Prefs.Mode, gui->Period);
			}
			else if (!Prefs_Save(&gui->Prefs))
			{
				DisplayBeep(NULL);
			}
			break;

		default:
			if (id >= MID_MODE && id < MID_MODE + MODE_COUNT)
			{
				ChangeMode(gui, id - MID_MODE);
			}
			else if (id >= MID_RATE && id < MID_RATE + RATE_COUNT)
			{
				gui->Period        = RateMs[id - MID_RATE];
				gui->Prefs.Period  = gui->Period;
				
				if (gui->Meter)
				{
					set(gui->Meter, MUIA_Meter_Period, gui->Period);
				}
				
				SyncMenus(gui);
			}
			break;
		}

		if (running && sigs)
		{
			sigs = Wait(sigs | SIGBREAKF_CTRL_C);

			if (sigs & SIGBREAKF_CTRL_C)
			{
				running = FALSE;
			}
		}
	}
}
