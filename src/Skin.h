#ifndef SKIN_H
#define SKIN_H

#include <exec/types.h>

#include "Png.h"

/*****************************************************************************
 *
 * A skin: the picture, and where each element goes on it, in pixels
 *
 * One skin is built in (the picture is compiled into the program). A skin read
 * from a file is the next step: the layout would come with it.
 *
 *****************************************************************************/

#define GAUGE_LAMPS (25)

struct SkinItem
{
	BOOL  Switch;  /* the element is shown */
	UWORD Left;
	UWORD Top;
	UWORD Width;
	UWORD Height;
};

struct SkinLayout
{
	struct SkinItem Chip;            /* the texts of the chip: clock, voltage, temperature, and the models above */
	struct SkinItem Gauge68k;
	struct SkinItem GaugePpc;
	struct SkinItem GaugeArm;
	struct SkinItem GaugeEfficiency;
	struct SkinItem Histogram;
	struct SkinItem Led68k;
	struct SkinItem LedPpc;
	struct SkinItem LedArm;
	struct SkinItem LedEfficiency;
	struct SkinItem LedCacheMiss;
	struct SkinItem StatusBar;       /* the strip at the bottom of the picture */

	struct SkinItem CloseBox;        /* where the picture draws its close box and depth box: */
	struct SkinItem DepthBox;        /* a click there acts as the gadget (borderless modes)  */

	UWORD LampWidth;                 /* the lamps of a gauge */
	UWORD LampSpace;

	UWORD StatusMargin;              /* the status bar is laid out from its texts: this many pixels at each side of a block, */
	UWORD StatusDivider;             /* and a divider this wide (dark, then light) between two blocks                       */

	UWORD ValuesRight;               /* the figures of the gauges end here, left of the unit the picture draws */
};

struct Skin
{
	struct PngImage Image;
	struct SkinLayout Layout;
};

/* The built-in skin: TRUE when its picture could be decoded */
BOOL Skin_LoadBuiltIn(struct Skin * skin);
VOID Skin_Free(struct Skin * skin);

#endif /* SKIN_H */
