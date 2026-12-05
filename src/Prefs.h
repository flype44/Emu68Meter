#ifndef PREFS_H
#define PREFS_H

#include <exec/types.h>

/* How the meter is shown: the settings kept in ENV:Emu68Meter.prefs and ENVARC:Emu68Meter.prefs */

#define MODE_WINDOW      (0)  /* a normal window, with its borders and title bar */
#define MODE_BACKDROP    (1)  /* the picture alone, behind all the windows (a backdrop window), moved by dragging it */
#define MODE_DRAGGABLE   (2)  /* the picture alone, an ordinary window moved by dragging it, with its depth box */
#define MODE_COUNT       (3)

struct Prefs
{
	LONG Mode;
	BOOL HasPosition;  /* Left and Top were saved */
	LONG Left;
	LONG Top;
	ULONG Period;      /* refresh period in milliseconds: 0 when none was saved */
};

VOID Prefs_Defaults(struct Prefs * prefs);

/* ENV: first, else ENVARC: (ENV: may not hold the file yet at boot). A missing file leaves the defaults. */
VOID Prefs_Load(struct Prefs * prefs);

/* To ENV: and ENVARC: : TRUE when both were written */
BOOL Prefs_Save(const struct Prefs * prefs);

#endif /* PREFS_H */
