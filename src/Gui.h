#ifndef GUI_H
#define GUI_H

#include <exec/types.h>
#include <libraries/mui.h>

#include "Prefs.h"
#include "Stats.h"

/*****************************************************************************
 *
 * The application: its menus, its window (made again when the mode changes),
 * its About window, and the loop that serves them
 *
 *****************************************************************************/

#define MID_QUIT      (0x4D01)
#define MID_HIDE      (0x4D02)
#define MID_ABOUT     (0x4D03)
#define MID_RESET     (0x4D04)
#define MID_SNAPSHOT  (0x4D05)
#define MID_ACTIVE    (0x4D06)  /* Exchange made the application active or inactive */
#define MID_MODE      (0x4D10)  /* + the mode: MID_MODE, MID_MODE + 1, MID_MODE + 2 */
#define MID_RATE      (0x4D20)  /* + the index of the refresh rate */

#define RATE_COUNT    (6)       /* the refresh rates of the menu */

struct Gui
{
	Object * App;
	Object * Window;     /* the window of the meter: NULL when closed */
	Object * Meter;      /* its meter */
	Object * AboutWindow;
	Object * AboutOk;

	Object * MnAbout;
	Object * MnAboutMUI;
	Object * MnHide;
	Object * MnQuit;
	Object * MnReset;
	Object * MnMode[MODE_COUNT];
	Object * MnRate[RATE_COUNT];
	Object * MnSnapshot;
	Object * MnMUI;

	struct Stats * Stats;
	struct Prefs   Prefs;   /* the mode in use, the position last seen or saved */
	ULONG          Period;  /* refresh period, in milliseconds */
};

/* The application, its menus and its window. FALSE when MUI cannot make them (or the program already runs). */
BOOL Gui_Create(struct Gui * gui, struct Stats * stats, const struct Prefs * prefs, LONG priority, ULONG period, BOOL iconified);

/* Serves the application until it is told to quit */
VOID Gui_Run(struct Gui * gui);

VOID Gui_Destroy(struct Gui * gui);

#endif /* GUI_H */
