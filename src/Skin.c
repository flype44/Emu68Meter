/**********************************************************
 **
 ** The built-in skin
 **
 ** The picture (381 x 263) is compiled into the program
 ** (SkinData.c). The table gives the place of each
 ** element on it.
 **
 **********************************************************/

#include <exec/types.h>

#include "Skin.h"
#include "SkinData.h"

STATIC const struct SkinLayout BuiltIn =
{
	{ TRUE,   23,  38,  73,  73 },  /* Chip            */
	{ TRUE,  185,  27,   0,  12 },  /* Gauge 68k       */
	{ TRUE,  185,  53,   0,  12 },  /* Gauge PPC       */
	{ TRUE,  185,  79,   0,  12 },  /* Gauge Arm       */
	{ TRUE,  185, 105,   0,  12 },  /* Gauge Efficiency */
	{ TRUE,   24, 147, 334,  62 },  /* Histogram       */
	{ TRUE,  158,  38,  13,   2 },  /* Led 68k         */
	{ TRUE,  158,  64,  13,   2 },  /* Led PPC         */
	{ TRUE,  158,  90,  13,   2 },  /* Led Arm         */
	{ TRUE,  158, 116,  13,   2 },  /* Led Efficiency  */
	{ FALSE,  27, 101,   4,   4 },  /* Led CacheMiss   */
	{ TRUE,    2, 250, 378,  12 },  /* StatusBar: what is inside the frame of the picture */
	{ TRUE,   12,  10,  10,  10 },  /* Close box       */
	{ TRUE,  363,   8,  14,  14 },  /* Depth box       */
	5,                              /* Lamp width      */
	2,                              /* Lamp space      */
	3,                              /* Status: margin  */
	2,                              /* Status: divider */
	139                             /* Gauge figures end (the units of the picture start at 141) */
};

BOOL Skin_LoadBuiltIn(struct Skin * skin)
{
	skin->Layout = BuiltIn;

	return (Png_Decode(SkinData, SkinDataSize, &skin->Image));
}

VOID Skin_Free(struct Skin * skin)
{
	Png_Free(&skin->Image);
}
