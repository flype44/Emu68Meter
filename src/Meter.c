/**********************************************************
 **
 ** The Meter class
 **
 ** One MUI area that draws everything itself. The picture
 ** of the skin is copied into an off-screen bitmap (the
 ** "canvas") every refresh, the gauges, the history and
 ** the texts are drawn over it with graphics.library, and
 ** the canvas is copied into the window: no flicker, and
 ** no coordinate depends on the borders or the theme.
 **
 ** The picture needs a screen that cybergraphics.library
 ** knows (the RTG screens of a PiStorm); on another screen
 ** the area stays flat and the numbers are drawn on it.
 **
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <devices/inputevent.h>
#include <exec/exec.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <intuition/intuition.h>
#include <libraries/keymap.h>
#include <libraries/mui.h>
#include <cybergraphics/cybergraphics.h>

#include <clib/alib_protos.h>
#include <proto/cybergraphics.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/utility.h>

#include <SDI_compiler.h>

#include "Log.h"
#include "Meter.h"
#include "Prefs.h"
#include "Skin.h"
#include "Stats.h"

/**********************************************************
 **
 ** Globals
 **
 **********************************************************/

struct MUI_CustomClass * MeterClass = NULL;

/* Not opened by libnix: the program lives on without it (and is flat on a screen that is not RTG) */

struct Library * CyberGfxBase = NULL;

struct MeterInfo MeterInfo;

#define BG2_R 51   /* the gray of lamps that are off and of the text boxes */
#define BG3_R 216  /* the light gray of the status bar                      */

struct MeterData
{
	struct Stats * stats;
	LONG           mode;
	ULONG          period;

	struct Skin    skin;
	UWORD          width;
	UWORD          height;

	struct BitMap * pristine;  /* the picture, converted for the screen */
	struct BitMap * canvas;    /* what is drawn, then copied into the window */
	struct RastPort rp;        /* a RastPort on the canvas */

	struct TextFont * font;

	LONG   lampPens[GAUGE_LAMPS];
	LONG   penGray;
	LONG   penLight;
	LONG   penRed;
	LONG   penBlack;
	LONG   penWhite;
	LONG   penShade;     /* the dark side of the bars between the cells of the status bar */

	struct MUI_InputHandlerNode ihn;
	struct MUI_EventHandlerNode ehn;
	BOOL   handlersOn;   /* set up: the event handler is on the window */
	BOOL   timerOn;      /* the timer of the application is on (not when the application is inactive) */
	BOOL   active;       /* Exchange: active */

	struct Gadget closeGadget;
	struct Gadget depthGadget;
	struct Gadget dragGadget;
	BOOL   gadgetsOn;
};

/**********************************************************
 **
 ** Text
 **
 **********************************************************/

STATIC VOID MeterText(struct MeterData * data, CONST_STRPTR s, LONG x, LONG y, LONG w, LONG apen, LONG bpen, BOOL erase, BOOL center, BOOL outline)
{
	struct RastPort * rp = &data->rp;

	ULONG sl = strlen(s);
	ULONG tl = TextLength(rp, s, sl);

	SetDrMd(rp, JAM1);

	if (center && w > (LONG)tl)
	{
		x += ((w - tl) >> 1);
	}

	if (erase)
	{
		SetAPen(rp, bpen);
		RectFill(rp, x, y - data->font->tf_YSize, x + tl + 1, y + 1);
	}

	if (outline)
	{
		SetAPen(rp, data->penBlack);
		Move(rp, x + 1, y + 1);
		Text(rp, s, sl);
	}

	SetAPen(rp, apen);
	Move(rp, x, y);
	Text(rp, s, sl);
}

/**********************************************************
 **
 ** Painting
 **
 **********************************************************/

STATIC VOID PaintLed(struct MeterData * data, const struct SkinItem * item, ULONG value, ULONG max)
{
	struct RastPort * rp = &data->rp;
	ULONG p;

	if (!item->Switch)
		return;

	if (max < 1)
		max = 1;

	p = (value * GAUGE_LAMPS) / max;

	if (p > GAUGE_LAMPS)
		p = GAUGE_LAMPS;

	SetAPen(rp, p ? data->lampPens[p - 1] : data->penGray);

	RectFill(rp, item->Left, item->Top, item->Left + item->Width, item->Top + item->Height - 1);
}

STATIC VOID PaintGauge(struct MeterData * data, const struct SkinItem * item, ULONG value, ULONG max)
{
	struct RastPort * rp = &data->rp;
	const struct SkinLayout * lay = &data->skin.Layout;

	ULONG x = item->Left, y = item->Top, h = item->Height, i, p;

	if (!item->Switch)
		return;

	if (max < 1)
		max = 1;

	p = (value * GAUGE_LAMPS) / max;

	if (p > GAUGE_LAMPS)
		p = GAUGE_LAMPS;

	/* Lamps on */

	for (i = 0; i < p; i++)
	{
		SetAPen(rp, data->lampPens[i]);
		RectFill(rp, x, y, x + lay->LampWidth, y + h);
		x += lay->LampWidth + lay->LampSpace;
	}

	/* Lamps off */

	SetAPen(rp, data->penGray);

	for (; i < GAUGE_LAMPS; i++)
	{
		RectFill(rp, x, y, x + lay->LampWidth, y + h);
		x += lay->LampWidth + lay->LampSpace;
	}
}

/* The history: the 68k above the middle line, the ARM below, three pixels a refresh, the newest on the right */

STATIC VOID PaintHistogram(struct MeterData * data)
{
	struct RastPort * rp = &data->rp;
	const struct SkinItem * item = &data->skin.Layout.Histogram;
	const struct Stats * st = data->stats;

	LONG x = item->Left, y = item->Top, w = item->Width, h = item->Height;
	LONG s = 3, mh = h >> 1, px = x + w, py = y + mh;
	ULONG k;

	if (!item->Switch)
		return;

	SetAPen(rp, data->penGray);
	RectFill(rp, x, y, x + w, y + h);

	/* From the oldest column to the newest: a column overlaps the right pixel of the one before */

	for (k = st->HistoryCount; k > 0; k--)
	{
		const struct StatsColumn * col = &st->History[(st->HistoryHead + STATS_HISTORY - (k - 1)) % STATS_HISTORY];

		LONG cx = px - s * (LONG)(k - 1);
		LONG h1 = col->Max68k ? (LONG)((col->Mips68k * mh) / col->Max68k) : 0;
		LONG h2 = col->MaxArm ? (LONG)((col->MipsArm * mh) / col->MaxArm) : 0;

		if (cx - s < x)
			continue;

		if (h1 > mh - 3) h1 = mh - 3;
		if (h2 > mh - 3) h2 = mh - 3;

		SetAPen(rp, data->penBlack);
		RectFill(rp, cx - s + 0, py - 2 - h1, cx - 0, py - 0);
		SetAPen(rp, data->lampPens[0]);
		RectFill(rp, cx - s + 1, py - 1 - h1, cx - 1, py - 1);

		SetAPen(rp, data->penBlack);
		RectFill(rp, cx - s + 0, py + 0, cx - 0, py + 2 + h2);
		SetAPen(rp, data->lampPens[0]);
		RectFill(rp, cx - s + 1, py + 1, cx - 1, py + 1 + h2);
	}
}

/* The clock, the voltage and the temperature on the chip, coloured by the temperature (0 to 85 degrees) */

STATIC VOID PaintChip(struct MeterData * data)
{
	const struct SkinItem * item = &data->skin.Layout.Chip;
	const struct Stats * st = data->stats;

	LONG x = item->Left, y = item->Top, w = item->Width, h = item->Height;
	LONG ysize = data->font->tf_YSize;
	ULONG p;

	if (!item->Switch)
		return;

	/* The models, above */

	MeterText(data, st->CpuModel, x, y + 4 + ysize,         w, data->penWhite, data->penGray, FALSE, TRUE, TRUE);
	MeterText(data, st->RPiModel, x, y + 4 + ysize + 4 + ysize, w, data->penWhite, data->penGray, FALSE, TRUE, TRUE);

	/* The values, below */

	p = (st->TemperatureTenths * GAUGE_LAMPS) / 850;

	if (p > GAUGE_LAMPS - 1)
		p = GAUGE_LAMPS - 1;

	y -= ysize;
	MeterText(data, st->Temperature, x, y + h, w, data->lampPens[p], data->penGray, TRUE, TRUE, TRUE);

	y -= 4 + ysize;
	MeterText(data, st->Voltage, x, y + h, w, data->lampPens[p], data->penGray, TRUE, TRUE, TRUE);

	y -= 4 + ysize;
	MeterText(data, st->ClockRate, x, y + h, w, data->lampPens[p], data->penGray, TRUE, TRUE, TRUE);
}

/* The status bar is laid out from what it has to say: one block per text, each with the same margin at both ends and a
   divider between two blocks. The version block is on the left and takes what the others leave; the others
   are packed against the right edge: [throttle] [volts] IC DC VBR [time]. Nothing is left unused. */

#define STATUS_BLOCKS (8)

struct StatusBlock
{
	CONST_STRPTR text;
	LONG         pen;
	CONST_STRPTR text2;   /* a second text after the first, of its own colour, or NULL */
	LONG         pen2;
	LONG         width;   /* of the block, the margins in */
};

/* A bar between two blocks, like the ones of the picture: dark, then light */

STATIC VOID PaintDivider(struct MeterData * data, LONG x, LONG top, LONG height)
{
	struct RastPort * rp = &data->rp;

	SetAPen(rp, data->penShade);
	RectFill(rp, x, top, x, top + height - 1);
	SetAPen(rp, data->penWhite);
	RectFill(rp, x + 1, top, x + 1, top + height - 1);
}

/* The version, as long as it fits: with its date, then without, then cut */

STATIC VOID FitVersion(struct MeterData * data, STRPTR id, LONG room)
{
	struct RastPort * rp = &data->rp;
	STRPTR date;
	LONG   len = strlen(id);

	if (TextLength(rp, id, len) <= room)
		return;

	if (date = strstr(id, " ("))
	{
		*date = 0;
		len = strlen(id);
	}

	while (len && TextLength(rp, id, len) > room)
	{
		id[--len] = 0;
	}
}

STATIC VOID PaintStatusBar(struct MeterData * data)
{
	struct RastPort * rp = &data->rp;
	const struct SkinLayout * lay = &data->skin.Layout;
	const struct SkinItem * bar = &lay->StatusBar;
	const struct Stats * st = data->stats;

	struct StatusBlock blocks[STATUS_BLOCKS];
	UBYTE id[sizeof(st->Emu68Id)];
	LONG  n = 0, i, y, x, right = 0, room, margin = lay->StatusMargin, divider = lay->StatusDivider;

	if (!bar->Switch)
		return;

	y = data->height - rp->TxHeight + 3;

	/* The blocks on the right, in order. The flags are red when off, the volts when under the limit */

	if (st->Throttle[0])
	{
		blocks[n].text = st->Throttle;  blocks[n].pen = data->penRed;  blocks[n].text2 = NULL;  n++;
	}

	if (st->Power[0])
	{
		blocks[n].text  = st->Power;     blocks[n].pen  = st->PowerLow ? data->penRed : data->penBlack;
		blocks[n].text2 = st->PowerMin[0] ? st->PowerMin : NULL;
		blocks[n].pen2  = st->PowerMinLow ? data->penRed : data->penBlack;
		n++;
	}

	blocks[n].text = "IC";   blocks[n].pen = (st->CpuCacr & (1UL << 15)) ? data->penBlack : data->penRed;  blocks[n].text2 = NULL;  n++;
	blocks[n].text = "DC";   blocks[n].pen = (st->CpuCacr & (1UL << 31)) ? data->penBlack : data->penRed;  blocks[n].text2 = NULL;  n++;
	blocks[n].text = "VBR";  blocks[n].pen = (st->CpuVbr != 0)           ? data->penBlack : data->penRed;  blocks[n].text2 = NULL;  n++;
	blocks[n].text = st->BootTime;  blocks[n].pen = data->penBlack;  blocks[n].text2 = NULL;  n++;

	for (i = 0; i < n; i++)
	{
		blocks[i].width = TextLength(rp, blocks[i].text, strlen(blocks[i].text)) + 2 * margin;

		if (blocks[i].text2)
			blocks[i].width += TextLength(rp, blocks[i].text2, strlen(blocks[i].text2));
		right += divider + blocks[i].width;
	}

	/* What is left on the left is the version's: the whole inside of the bar is repainted, over the picture's */

	SetAPen(rp, data->penLight);
	RectFill(rp, bar->Left, bar->Top, bar->Left + bar->Width - 1, bar->Top + bar->Height - 1);

	room = bar->Width - right - 2 * margin;

	if (room > 0)
	{
		strcpy(id, st->Emu68Id);
		FitVersion(data, id, room);

		MeterText(data, id, bar->Left + margin, y, 0, data->penBlack, data->penLight, FALSE, FALSE, FALSE);
	}

	/* From the end of the version's block to the right edge */

	x = bar->Left + bar->Width - right;

	for (i = 0; i < n; i++)
	{
		PaintDivider(data, x, bar->Top, bar->Height);

		MeterText(data, blocks[i].text, x + divider + margin, y, 0, blocks[i].pen, data->penLight, FALSE, FALSE, FALSE);

		if (blocks[i].text2)
		{
			MeterText(data, blocks[i].text2, x + divider + margin + TextLength(rp, blocks[i].text, strlen(blocks[i].text)), y, 0,
				blocks[i].pen2, data->penLight, FALSE, FALSE, FALSE);
		}

		x += divider + blocks[i].width;
	}
}

/* A figure of a gauge, ending at the units of the picture: the value now, and under it the maximum */

STATIC VOID PaintFigures(struct MeterData * data, const struct SkinItem * item, ULONG now, ULONG max)
{
	const struct SkinLayout * lay = &data->skin.Layout;
	UBYTE s[16];
	LONG  x;

	if (!item->Switch)
		return;

	sprintf(s, "%lu", now);
	x = lay->ValuesRight - TextLength(&data->rp, s, strlen(s));
	MeterText(data, s, x, item->Top + 4, 0, data->penWhite, data->penGray, FALSE, FALSE, TRUE);

	sprintf(s, "%lu", max);
	x = lay->ValuesRight - TextLength(&data->rp, s, strlen(s));
	MeterText(data, s, x, item->Top + 14, 0, data->penLight, data->penGray, FALSE, FALSE, TRUE);
}

/* Everything, into the canvas */

STATIC VOID Paint(struct MeterData * data)
{
	const struct SkinLayout * lay = &data->skin.Layout;
	const struct Stats * st = data->stats;

	BltBitMap(data->pristine, 0, 0, data->canvas, 0, 0, data->width, data->height, 0xC0, 0xFF, NULL);

	SetFont(&data->rp, data->font);

	PaintLed(data, &lay->Led68k,        st->Mips68k,   st->Max68k);
	PaintLed(data, &lay->LedPpc,        st->MipsPpc,   st->MaxPpc);
	PaintLed(data, &lay->LedArm,        st->MipsArm,   st->MaxArm);
	PaintLed(data, &lay->LedEfficiency, st->MipsRatio, 100);
	PaintLed(data, &lay->LedCacheMiss,  st->JitMiss,   st->MaxMiss);

	PaintGauge(data, &lay->Gauge68k,        st->Mips68k,   st->Max68k);
	PaintGauge(data, &lay->GaugePpc,        st->MipsPpc,   st->MaxPpc);
	PaintGauge(data, &lay->GaugeArm,        st->MipsArm,   st->MaxArm);
	PaintGauge(data, &lay->GaugeEfficiency, st->MipsRatio, 100);

	PaintFigures(data, &lay->Gauge68k,        st->Mips68k,   st->Max68k);

	/* Without the PowerPC JIT its row stays dark and has no figures */

	if (st->HasPpc)
		PaintFigures(data, &lay->GaugePpc,    st->MipsPpc,   st->MaxPpc);

	PaintFigures(data, &lay->GaugeArm,        st->MipsArm,   st->MaxArm);
	PaintFigures(data, &lay->GaugeEfficiency, st->MipsRatio, st->MaxRatio);

	PaintHistogram(data);
	PaintChip(data);
	PaintStatusBar(data);
}

/**********************************************************
 **
 ** The picture, for the screen
 **
 **********************************************************/

STATIC VOID FreeBitMaps(struct MeterData * data)
{
	if (data->pristine)
	{
		FreeBitMap(data->pristine);
		data->pristine = NULL;
	}

	if (data->canvas)
	{
		FreeBitMap(data->canvas);
		data->canvas = NULL;
	}
}

/* The picture and the canvas, in the format of the screen (a bitmap friend of its own): FALSE on a screen that is not RTG */

STATIC BOOL MakeBitMaps(struct MeterData * data, struct Screen * screen)
{
	struct BitMap * friendBm = screen->RastPort.BitMap;
	struct RastPort tmp;
	ULONG depth;

	if (!CyberGfxBase || !data->skin.Image.Argb)
		return (FALSE);

	depth = GetBitMapAttr(friendBm, BMA_DEPTH);

	if (depth < 15 || !GetCyberMapAttr(friendBm, CYBRMATTR_ISCYBERGFX))
		return (FALSE);

	data->pristine = AllocBitMap(data->width, data->height, depth, BMF_MINPLANES, friendBm);
	data->canvas   = AllocBitMap(data->width, data->height, depth, BMF_MINPLANES, friendBm);

	if (!data->pristine || !data->canvas)
	{
		FreeBitMaps(data);
		return (FALSE);
	}

	InitRastPort(&tmp);
	tmp.BitMap = data->pristine;

	WritePixelArray(data->skin.Image.Argb, 0, 0, data->width * 4, &tmp, 0, 0, data->width, data->height, RECTFMT_ARGB);

	InitRastPort(&data->rp);
	data->rp.BitMap = data->canvas;

	return (TRUE);
}

/**********************************************************
 **
 ** Pens and font
 **
 **********************************************************/

#define OBP(r, g, b) ObtainBestPen(cm, RGB32(r), RGB32(g), RGB32(b), OBP_Precision, PRECISION_EXACT, TAG_END)
#define RGB32(c) ((ULONG)(c)<<24|(ULONG)(c)<<16|(ULONG)(c)<<8|(ULONG)(c))

STATIC VOID ObtainPens(struct MeterData * data, struct ColorMap * cm)
{
	STATIC const UBYTE lamps[GAUGE_LAMPS][3] = {
		{144, 213,  22}, {144, 213,  22}, {159, 215,   6}, {159, 215,   6}, {173, 215,  11},
		{173, 215,  11}, {187, 215,  17}, {187, 215,  17}, {200, 215,  24}, {200, 215,  24},
		{214, 216,  27}, {214, 216,  27}, {228, 216,  34}, {228, 216,  34}, {242, 217,  39},
		{242, 217,  39}, {255, 217,  46}, {255, 217,  46}, {254, 186,  43}, {255, 155,  41},
		{254, 124,  38}, {253,  92,  37}, {252,  63,  34}, {253,  30,  31}, {250,   0,  28} };

	ULONG i;

	data->penGray  = OBP(BG2_R, BG2_R, BG2_R);
	data->penLight = OBP(BG3_R, BG3_R, BG3_R);
	data->penRed   = OBP(255, 0, 0);
	data->penBlack = OBP(0, 0, 0);
	data->penWhite = OBP(255, 255, 255);
	data->penShade = OBP(144, 144, 144);

	for (i = 0; i < GAUGE_LAMPS; i++)
	{
		data->lampPens[i] = OBP(lamps[i][0], lamps[i][1], lamps[i][2]);
	}
}

STATIC VOID ReleasePens(struct MeterData * data, struct ColorMap * cm)
{
	ULONG i;

	/* A pen that was not obtained is -1, and ReleasePen() does nothing with it */

	ReleasePen(cm, data->penGray);
	ReleasePen(cm, data->penLight);
	ReleasePen(cm, data->penRed);
	ReleasePen(cm, data->penBlack);
	ReleasePen(cm, data->penWhite);
	ReleasePen(cm, data->penShade);

	for (i = 0; i < GAUGE_LAMPS; i++)
	{
		ReleasePen(cm, data->lampPens[i]);
		data->lampPens[i] = -1;
	}

	data->penGray = data->penLight = data->penRed = data->penBlack = data->penWhite = data->penShade = -1;
}

/**********************************************************
 **
 ** Methods
 **
 **********************************************************/

STATIC ULONG MeterNew(struct IClass * cl, Object * obj, struct opSet * msg)
{
	struct opSet ops;
	struct TagItem tags[9];
	struct MeterData * data;
	struct TagItem * tag;
	struct TagItem * list = msg->ops_AttrList;

	/* The area draws all of it: no background, no frame, no margin */

	tags[0].ti_Tag = MUIA_FillArea;   tags[0].ti_Data = FALSE;
	tags[1].ti_Tag = MUIA_Frame;      tags[1].ti_Data = MUIV_Frame_None;
	tags[2].ti_Tag = MUIA_InnerLeft;  tags[2].ti_Data = 0;
	tags[3].ti_Tag = MUIA_InnerRight; tags[3].ti_Data = 0;
	tags[4].ti_Tag = MUIA_InnerTop;   tags[4].ti_Data = 0;
	tags[5].ti_Tag = MUIA_InnerBottom;tags[5].ti_Data = 0;
	tags[6].ti_Tag = TAG_MORE;        tags[6].ti_Data = (ULONG)list;
	tags[7].ti_Tag = TAG_DONE;

	ops = *msg;
	ops.ops_AttrList = tags;

	if (!(obj = (Object *)DoSuperMethodA(cl, obj, (Msg)&ops)))
	{
		return (0);
	}

	data = INST_DATA(cl, obj);

	memset(data, 0, sizeof(struct MeterData));

	data->mode   = MODE_WINDOW;
	data->active = TRUE;
	data->period = 250;
	data->width  = 381;
	data->height = 237;

	data->penGray = data->penLight = data->penRed = data->penBlack = data->penWhite = data->penShade = -1;
	memset(data->lampPens, 0xFF, sizeof(data->lampPens));

	if (tag = FindTagItem(MUIA_Meter_Stats, list))
		data->stats = (struct Stats *)tag->ti_Data;

	if (tag = FindTagItem(MUIA_Meter_Mode, list))
		data->mode = tag->ti_Data;

	if (tag = FindTagItem(MUIA_Meter_Period, list))
		data->period = tag->ti_Data;

	if (data->period < 50)
		data->period = 50;

	if (data->period > 60000)
		data->period = 60000;

	if (!data->stats)
	{
		CoerceMethod(cl, obj, OM_DISPOSE);
		return (0);
	}

	return ((ULONG)obj);
}

STATIC ULONG MeterSetup(struct IClass * cl, Object * obj, Msg msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	struct ColorMap * cm;

	if (!DoSuperMethodA(cl, obj, msg))
	{
		return (FALSE);
	}

	cm = _screen(obj)->ViewPort.ColorMap;

	/* The skin; without its picture the area keeps a size and stays flat */

	if (Skin_LoadBuiltIn(&data->skin))
	{
		data->width  = data->skin.Image.Width;
		data->height = data->skin.Image.Height;
	}

	if (!CyberGfxBase)
	{
		CyberGfxBase = OpenLibrary("cybergraphics.library", 40);
	}

	MeterInfo.Setups++;
	MeterInfo.Period        = data->period;
	MeterInfo.PictureWidth  = data->width;
	MeterInfo.PictureHeight = data->height;
	MeterInfo.Rtg           = MakeBitMaps(data, _screen(obj));
	MeterInfo.Depth         = GetBitMapAttr(_screen(obj)->RastPort.BitMap, BMA_DEPTH);
	
	Log("setup %lu: skin %lux%lu, screen depth %lu, cybergraphics %s, picture %s", MeterInfo.Setups,
		MeterInfo.PictureWidth, MeterInfo.PictureHeight, MeterInfo.Depth,
		CyberGfxBase ? "yes" : "no", MeterInfo.Rtg ? "made" : "FLAT (no RTG screen or no picture)");

	/* The picture is converted: its pixels are not needed any more */

	Png_Free(&data->skin.Image);

	if (cm)
	{
		ObtainPens(data, cm);
		
		MeterInfo.Pens = (data->penGray >= 0) + (data->penLight >= 0) + (data->penRed >= 0) +
			(data->penBlack >= 0) + (data->penWhite >= 0) + (data->penShade >= 0);
		
		{
			ULONG i;
			
			for (i = 0; i < GAUGE_LAMPS; i++)
				MeterInfo.Pens += (data->lampPens[i] >= 0);
		}
	}

	/* The font is MUI's, never the program's: the one the object inherits (the Normal font of the user's MUI settings, the
	   system's when they set none) */
	
	data->font = _font(obj);
	
	/* The name of a font is not ours to size: a TTF can carry a long one, and MeterInfo.Font holds 40 bytes */

	strncpy(MeterInfo.Font, data->font && data->font->tf_Message.mn_Node.ln_Name ? (STRPTR)data->font->tf_Message.mn_Node.ln_Name : (STRPTR)"none", sizeof(MeterInfo.Font) - 1);
	MeterInfo.Font[sizeof(MeterInfo.Font) - 1] = '\0';
	
	Log("setup: %ld pens of 30, font %s %ld, refresh %lu ms", MeterInfo.Pens, MeterInfo.Font,
		data->font ? (LONG)data->font->tf_YSize : 0L, data->period);

	/* The refresh, and the keys and gadgets of the window */

	Stats_Rearm(data->stats);

	data->ihn.ihn_Object  = obj;
	data->ihn.ihn_Millis  = data->period;
	data->ihn.ihn_Flags   = MUIIHNF_TIMER;
	data->ihn.ihn_Method  = MUIM_Meter_Tick;

	/* Inactive in Exchange: the program does nothing, it waits. The timer is only there when the application is active. */

	{
		ULONG active = TRUE;

		get(_app(obj), MUIA_Application_Active, &active);
		data->active = (active != 0);
	}

	MeterInfo.Active = data->active;

	if (data->active)
	{
		DoMethod(_app(obj), MUIM_Application_AddInputHandler, (ULONG)&data->ihn);
		data->timerOn  = TRUE;
		MeterInfo.Timer = TRUE;
	}
	else
	{
		Log("setup: the application is inactive in Exchange, no timer");
	}

	data->ehn.ehn_Priority = 0;
	data->ehn.ehn_Flags    = 0;
	data->ehn.ehn_Object   = obj;
	data->ehn.ehn_Class    = cl;
	data->ehn.ehn_Events   = IDCMP_RAWKEY | IDCMP_GADGETUP;

	DoMethod(_win(obj), MUIM_Window_AddEventHandler, (ULONG)&data->ehn);

	data->handlersOn = TRUE;

	return (TRUE);
}

STATIC ULONG MeterCleanup(struct IClass * cl, Object * obj, Msg msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	struct ColorMap * cm = _screen(obj)->ViewPort.ColorMap;

	MeterInfo.Cleanups++;
	Log("cleanup %lu", MeterInfo.Cleanups);
	
	if (data->handlersOn)
	{
		DoMethod(_win(obj), MUIM_Window_RemEventHandler, (ULONG)&data->ehn);
		data->handlersOn = FALSE;

		if (data->timerOn)
		{
			DoMethod(_app(obj), MUIM_Application_RemInputHandler, (ULONG)&data->ihn);
			data->timerOn   = FALSE;
			MeterInfo.Timer = FALSE;
		}
	}

	FreeBitMaps(data);

	if (cm)
	{
		ReleasePens(data, cm);
	}

	data->font = NULL;

	Skin_Free(&data->skin);

	return (DoSuperMethodA(cl, obj, msg));
}

/* The gadgets under the picture, in the borderless modes (the window has none of its own): the two boxes
   the picture draws at its top corners, and in the draggable mode the whole picture drags the window */

STATIC VOID InitGadget(struct Gadget * g, LONG left, LONG top, LONG width, LONG height, UWORD type, UWORD activation, UWORD id)
{
	memset(g, 0, sizeof(struct Gadget));

	g->LeftEdge   = left;
	g->TopEdge    = top;
	g->Width      = width;
	g->Height     = height;
	g->Flags      = GFLG_GADGHNONE;
	g->Activation = activation;
	g->GadgetType = type;
	g->GadgetID   = id;
}

STATIC ULONG MeterShow(struct IClass * cl, Object * obj, Msg msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	const struct SkinLayout * lay = &data->skin.Layout;
	struct Window * win;

	if (!DoSuperMethodA(cl, obj, msg))
	{
		return (FALSE);
	}

	win = _window(obj);
	
	MeterInfo.Left  = _mleft(obj);
	MeterInfo.Top   = _mtop(obj);
	MeterInfo.Width = _mwidth(obj);
	MeterInfo.Height = _mheight(obj);
	
	if (win)
		Log("show: window at %ld,%ld size %ldx%ld, picture at %ld,%ld in a rectangle of %ldx%ld, mode %ld",
			(LONG)win->LeftEdge, (LONG)win->TopEdge, (LONG)win->Width, (LONG)win->Height,
			MeterInfo.Left, MeterInfo.Top, MeterInfo.Width, MeterInfo.Height, data->mode);

	if (data->mode != MODE_WINDOW && win && !data->gadgetsOn)
	{
		/* In the order that Intuition tries them: the boxes first, the picture last */

		InitGadget(&data->closeGadget, _mleft(obj) + lay->CloseBox.Left, _mtop(obj) + lay->CloseBox.Top,
			lay->CloseBox.Width, lay->CloseBox.Height, GTYP_BOOLGADGET, GACT_RELVERIFY, 101);
		InitGadget(&data->depthGadget, _mleft(obj) + lay->DepthBox.Left, _mtop(obj) + lay->DepthBox.Top,
			lay->DepthBox.Width, lay->DepthBox.Height, GTYP_BOOLGADGET, GACT_RELVERIFY, 102);

		AddGadget(win, &data->closeGadget, -1);
		/* A backdrop window is always behind the others: a depth box would do nothing */

		if (data->mode != MODE_BACKDROP)
			AddGadget(win, &data->depthGadget, -1);

		/* Both borderless modes are moved by dragging the picture */

		InitGadget(&data->dragGadget, _mleft(obj), _mtop(obj), data->width, data->height, GTYP_WDRAGGING, 0, 100);
		AddGadget(win, &data->dragGadget, -1);

		data->gadgetsOn = TRUE;
		MeterInfo.Gadgets = TRUE;
		
		Log("show: gadgets added (close, %sdrag)", data->mode == MODE_BACKDROP ? "" : "depth, ");
	}

	return (TRUE);
}

STATIC ULONG MeterHide(struct IClass * cl, Object * obj, Msg msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	struct Window * win = _window(obj);

	if (data->gadgetsOn && win)
	{
		RemoveGadget(win, &data->dragGadget);

		if (data->mode != MODE_BACKDROP)
			RemoveGadget(win, &data->depthGadget);

		RemoveGadget(win, &data->closeGadget);

		data->gadgetsOn = FALSE;
		MeterInfo.Gadgets = FALSE;
	}

	return (DoSuperMethodA(cl, obj, msg));
}

/* The size of the picture, fixed: a skin has no size to choose */

STATIC ULONG MeterAskMinMax(struct IClass * cl, Object * obj, struct MUIP_AskMinMax * msg)
{
	struct MeterData * data = INST_DATA(cl, obj);

	DoSuperMethodA(cl, obj, (Msg)msg);

	msg->MinMaxInfo->MinWidth  += data->width;
	msg->MinMaxInfo->DefWidth  += data->width;
	msg->MinMaxInfo->MaxWidth  += data->width;
	msg->MinMaxInfo->MinHeight += data->height;
	msg->MinMaxInfo->DefHeight += data->height;
	msg->MinMaxInfo->MaxHeight += data->height;

	return (0);
}

STATIC ULONG MeterDraw(struct IClass * cl, Object * obj, struct MUIP_Draw * msg)
{
	struct MeterData * data = INST_DATA(cl, obj);

	DoSuperMethodA(cl, obj, (Msg)msg);

	MeterInfo.Draws++;
	
	if (MeterInfo.Draws == 1)
		Log("draw 1: flags 0x%lx, rectangle %ldx%ld at %ld,%ld", msg->flags, (LONG)_mwidth(obj), (LONG)_mheight(obj),
			(LONG)_mleft(obj), (LONG)_mtop(obj));
	
	if (!(msg->flags & (MADF_DRAWOBJECT | MADF_DRAWUPDATE)))
	{
		return (0);
	}

	if (data->canvas && data->font)
	{
		Paint(data);

		BltBitMapRastPort(data->canvas, 0, 0, _rp(obj), _mleft(obj), _mtop(obj), data->width, data->height, 0xC0);
	}
	else
	{
		/* No RTG screen, or no picture: the area is flat */

		SetAPen(_rp(obj), data->penGray >= 0 ? data->penGray : 0);
		RectFill(_rp(obj), _mleft(obj), _mtop(obj), _mleft(obj) + data->width - 1, _mtop(obj) + data->height - 1);
	}

	return (0);
}

/* A new refresh period, while the window is open: the timer of the application is taken out and put back */

STATIC ULONG MeterSet(struct IClass * cl, Object * obj, struct opSet * msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	struct TagItem * tag;
	
	if (tag = FindTagItem(MUIA_Meter_Period, msg->ops_AttrList))
	{
		ULONG period = tag->ti_Data;
		
		if (period < 50)
			period = 50;
		
		if (period > 60000)
			period = 60000;
		
		if (period != data->period)
		{
			if (data->timerOn)
				DoMethod(_app(obj), MUIM_Application_RemInputHandler, (ULONG)&data->ihn);
			
			data->period         = period;
			data->ihn.ihn_Millis = period;
			MeterInfo.Period     = period;
			
			if (data->timerOn)
				DoMethod(_app(obj), MUIM_Application_AddInputHandler, (ULONG)&data->ihn);
			
			Log("refresh period %lu ms", period);
		}
	}
	
	/* Active / inactive (Exchange): inactive takes the timer out, so that nothing wakes the program up any more */

	if (tag = FindTagItem(MUIA_Meter_Active, msg->ops_AttrList))
	{
		BOOL active = (tag->ti_Data != 0);

		if (active != data->active)
		{
			data->active     = active;
			MeterInfo.Active = active;

			if (data->handlersOn)
			{
				if (active && !data->timerOn)
				{
					Stats_Rearm(data->stats);
					DoMethod(_app(obj), MUIM_Application_AddInputHandler, (ULONG)&data->ihn);
					data->timerOn   = TRUE;
					MeterInfo.Timer = TRUE;
				}
				else if (!active && data->timerOn)
				{
					DoMethod(_app(obj), MUIM_Application_RemInputHandler, (ULONG)&data->ihn);
					data->timerOn   = FALSE;
					MeterInfo.Timer = FALSE;
				}
			}

			Log("the application is %s in Exchange: %s", active ? "active" : "inactive",
				active ? "the timer is back" : "no timer, nothing collected, nothing drawn");
		}
	}

	return (DoSuperMethodA(cl, obj, (Msg)msg));
}

STATIC ULONG MeterTick(struct IClass * cl, Object * obj, Msg msg)
{
	struct MeterData * data = INST_DATA(cl, obj);

	(void)msg;

	/* A tick that was already on its way when the application became inactive */

	if (!data->active)
	{
		return (TRUE);
	}

	Stats_Update(data->stats);
	
	MeterInfo.Ticks++;
	
	Log("tick %lu: 68k %lu arm %lu eff %lu%% miss %lu, %s, history %lu, draws %lu", MeterInfo.Ticks,
		data->stats->Mips68k, data->stats->MipsArm, data->stats->MipsRatio, data->stats->JitMiss,
		data->stats->Temperature, data->stats->HistoryCount, MeterInfo.Draws);

	MUI_Redraw(obj, MADF_DRAWUPDATE);

	return (TRUE);
}

/* Del forgets the maxima, Esc quits; the two boxes of the picture (borderless modes) are gadgets that answer here */

STATIC ULONG MeterHandleEvent(struct IClass * cl, Object * obj, struct MUIP_HandleEvent * msg)
{
	struct MeterData * data = INST_DATA(cl, obj);
	struct IntuiMessage * imsg = msg->imsg;

	if (!imsg)
	{
		return (0);
	}

	Log("event: class 0x%lx code 0x%lx address %lx (close %lx, depth %lx)", imsg->Class, (ULONG)imsg->Code,
		(ULONG)imsg->IAddress, (ULONG)&data->closeGadget, (ULONG)&data->depthGadget);
	
	if (imsg->Class == IDCMP_RAWKEY && !(imsg->Code & IECODE_UP_PREFIX))
	{
		if (imsg->Code == RAWKEY_DEL)
		{
			Stats_ResetMax(data->stats);
			MUI_Redraw(obj, MADF_DRAWUPDATE);
			return (MUI_EventHandlerRC_Eat);
		}

		if (imsg->Code == RAWKEY_ESC)
		{
			DoMethod(_app(obj), MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
			return (MUI_EventHandlerRC_Eat);
		}
	}

	if (imsg->Class == IDCMP_GADGETUP)
	{
		if (imsg->IAddress == (APTR)&data->closeGadget)
		{
			DoMethod(_app(obj), MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
			return (MUI_EventHandlerRC_Eat);
		}

		if (imsg->IAddress == (APTR)&data->depthGadget)
		{
			struct Window * win = _window(obj);

			BOOL isFront = (win->WScreen->FirstWindow == win);

			Log("depth box: the window is %s, sent %s", isFront ? "in front" : "behind", isFront ? "to back" : "to front");

			if (isFront)
				WindowToBack(win);
			else
				WindowToFront(win);

			return (MUI_EventHandlerRC_Eat);
		}
	}

	return (0);
}

STATIC ULONG ASM MeterDispatch(REG(a0, struct IClass * cl), REG(a2, Object * obj), REG(a1, Msg msg))
{
	switch (msg->MethodID)
	{
	case OM_NEW:             return (MeterNew(cl, obj, (struct opSet *)msg));
	case OM_SET:             return (MeterSet(cl, obj, (struct opSet *)msg));
	case MUIM_Setup:         return (MeterSetup(cl, obj, msg));
	case MUIM_Cleanup:       return (MeterCleanup(cl, obj, msg));
	case MUIM_Show:          return (MeterShow(cl, obj, msg));
	case MUIM_Hide:          return (MeterHide(cl, obj, msg));
	case MUIM_AskMinMax:     return (MeterAskMinMax(cl, obj, (struct MUIP_AskMinMax *)msg));
	case MUIM_Draw:          return (MeterDraw(cl, obj, (struct MUIP_Draw *)msg));
	case MUIM_HandleEvent:   return (MeterHandleEvent(cl, obj, (struct MUIP_HandleEvent *)msg));
	case MUIM_Meter_Tick:    return (MeterTick(cl, obj, msg));
	}

	return (DoSuperMethodA(cl, obj, msg));
}

/**********************************************************
 **
 ** The class
 **
 **********************************************************/

Object * Meter_New(struct Stats * stats, LONG mode, ULONG period)
{
	return ((Object *)NewObject(MeterClass->mcc_Class, NULL,
		MUIA_Meter_Stats,  (ULONG)stats,
		MUIA_Meter_Mode,   mode,
		MUIA_Meter_Period, period,
		TAG_DONE));
}

BOOL Meter_InitClass(VOID)
{
	MeterClass = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct MeterData), (APTR)MeterDispatch);

	return (MeterClass != NULL);
}

VOID Meter_FreeClass(VOID)
{
	if (MeterClass)
	{
		MUI_DeleteCustomClass(MeterClass);
		MeterClass = NULL;
	}

	if (CyberGfxBase)
	{
		CloseLibrary(CyberGfxBase);
		CyberGfxBase = NULL;
	}
}
