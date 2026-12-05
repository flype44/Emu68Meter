#ifndef METER_H
#define METER_H

#include <exec/types.h>
#include <utility/tagitem.h>
#include <libraries/mui.h>

#include "Stats.h"

/*****************************************************************************
 *
 * The Meter class: a MUI area that draws the whole meter by itself
 *
 * It is a subclass of Area (MUIC_Area). It paints the picture of the skin and
 * the gauges, the history and the texts over it, off screen, then copies the
 * result into its rectangle: every coordinate is relative to the picture, so
 * the borders and the theme of the window change nothing.
 *
 *****************************************************************************/

#define MUIA_Meter_Stats   (TAG_USER | 0x4D530001)  /* [I..] struct Stats * : what to show        */
#define MUIA_Meter_Mode    (TAG_USER | 0x4D530002)  /* [I..] LONG MODE_xxx: the borderless modes get their gadgets */
#define MUIA_Meter_Period  (TAG_USER | 0x4D530003)  /* [IS.] ULONG: refresh period, in milliseconds (the program offers 100 ms to 5 s) */

#define MUIA_Meter_Active  (TAG_USER | 0x4D530004)  /* [.S.] BOOL: the application is active (Exchange). Inactive: no timer, nothing collected, nothing drawn */

#define MUIM_Meter_Tick    (TAG_USER | 0x4D530010)  /* the refresh: sent by the application's timer */

/* What the class has done, for STATUS (ARexx) and the log: one meter exists at a time */

struct MeterInfo
{
	ULONG Setups;
	ULONG Cleanups;
	ULONG Draws;
	ULONG Ticks;
	BOOL  Rtg;           /* the picture could be made for the screen */
	ULONG Depth;         /* depth of the screen's bitmap */
	ULONG PictureWidth;
	ULONG PictureHeight;
	LONG  Left;          /* where the picture is in the window (_mleft, _mtop) */
	LONG  Top;
	LONG  Width;         /* the rectangle MUI gave the object */
	LONG  Height;
	BOOL  Gadgets;       /* the gadgets of the borderless modes are on the window */
	LONG  Pens;          /* pens obtained, of 30 */
	UBYTE Font[40];
	ULONG Period;        /* refresh period in milliseconds */
	BOOL  Active;        /* the application is active (Exchange) */
	BOOL  Timer;         /* the timer of the application is on: the program wakes up to refresh */
};

extern struct MeterInfo MeterInfo;
extern struct MUI_CustomClass * MeterClass;

BOOL Meter_InitClass(VOID);
VOID Meter_FreeClass(VOID);

/* Made by a function: a macro that opens NewObject( cannot nest in the MUI macros of a window (their arguments are
   read before End is expanded) */
Object * Meter_New(struct Stats * stats, LONG mode, ULONG period);

#endif /* METER_H */
