/**********************************************************
 **
 ** What the meter shows: read from Emu68 and the VideoCore
 **
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <exec/execbase.h>
#include <exec/types.h>

#include <proto/exec.h>

#include "Assembly.h"
#include "DeviceTree.h"
#include "MailBox.h"
#include "Thermal.h"
#include "Stats.h"

/**********************************************************
 **
 ** Globals
 **
 **********************************************************/

#ifndef AFB_68060
#define AFB_68060 (7)
#define AFF_68060 (1<<AFB_68060)
#endif

#ifndef AFB_68080
#define AFB_68080 (10)
#define AFF_68080 (1<<AFB_68080)
#endif

/* The model of the Raspberry Pi, by the type bits (4 to 11) of the revision code */

STATIC STRPTR RPiModel[] =
{
	"RPi1A",     /* 0x00 */
	"RPi1B",     /* 0x01 */
	"RPi1A+",    /* 0x02 */
	"RPi1B+",    /* 0x03 */
	"RPi2B",     /* 0x04 */
	"RPiAlpha",  /* 0x05 */
	"RPiCM1",    /* 0x06 */
	"RPi2A",     /* 0x07 */
	"RPi3B",     /* 0x08 */
	"RPiZero",   /* 0x09 */
	"RPiCM3",    /* 0x0A */
	"RPi?",      /* 0x0B */
	"RPiZeroW",  /* 0x0C */
	"RPi3B+",    /* 0x0D */
	"RPi3A+",    /* 0x0E */
	"RPi?",      /* 0x0F */
	"RPiCM3+",   /* 0x10 */
	"RPi4B",     /* 0x11 */
	"RPiZero2W", /* 0x12 */
	"Pi400",     /* 0x13 */
	"RPiCM4",    /* 0x14 */
	"RPiCM4S",   /* 0x15 */
	"RPi?",      /* 0x16 */
	"RPi5",      /* 0x17 */
	"RPiCM5",    /* 0x18 */
	"Pi500",     /* 0x19 */
	"RPiCM5L",   /* 0x1A */
	"RPiCM0"     /* 0x1B */
};

#define RPIMODEL_COUNT (sizeof(RPiModel) / sizeof(RPiModel[0]))

/* The buffer GetPropStr() fills */

STATIC UBYTE Scratch[PROPSTR_SIZE];

/**********************************************************
 **
 ** Time since the Raspberry Pi started
 **
 **********************************************************/

STATIC ULONG GetEmu68Seconds(VOID)
{
	APTR  oldSysStack;
	ULONG hi = 0, lo = 0, frq = 0;

	if (oldSysStack = SuperState())
	{
		/* The 64-bit counter is read in two halves: read the high one again,
		   a carry from the low half between the two reads would add 2^32 ticks */

		do
		{
			hi = GetCntValHi();
			lo = GetCntValLo();
		}
		while (hi != GetCntValHi());

		frq = GetCntFreq();

		UserState(oldSysStack);
	}

	return (frq ? Div64(lo, hi, frq) : 0);
}

STATIC VOID FormatBootTime(UBYTE * str, ULONG s)
{
	ULONG h = s / 3600;
	ULONG m = (s % 3600) / 60;

	s %= 60;

	if (h == 0 && m == 0)
		sprintf(str, "%02lu secs", s);
	else if (h == 0)
		sprintf(str, "%02lum%02lus", m, s);
	else
		sprintf(str, "%luh%02lum", h, m);   /* the seconds say nothing after an hour, and the status bar is short of room */
}

/* A clock rate in Hz, as "1.8 GHz" (tenths) */

STATIC VOID FormatGHz(UBYTE * str, ULONG hz)
{
	ULONG t = (hz + 50000000UL) / 100000000UL;

	sprintf(str, "%lu.%lu GHz", t / 10, t % 10);
}

/**********************************************************
 **
 ** Stats_Init()
 **
 **********************************************************/

VOID Stats_Init(struct Stats * stats, BOOL dry)
{
	STRPTR s, cpu;
	ULONG  a;
	UWORD  attn = SysBase->AttnFlags;

	memset(stats, 0, sizeof(struct Stats));

	stats->Dry     = dry;
	stats->SlowDue = TRUE;

	/* CPU model, as seen by AmigaOS */

	cpu = "MC68000";
	if (attn & AFF_68010) cpu = "MC68010";
	if (attn & AFF_68020) cpu = "MC68020";
	if (attn & AFF_68030) cpu = "MC68030";
	if (attn & AFF_68040) cpu = "MC68040";
	if (attn & AFF_68060) cpu = "MC68060";
	if (attn & AFF_68080) cpu = "MC68080";

	sprintf(stats->CpuModel, "%s%s", cpu,
		(attn & (AFF_68881 | AFF_68882 | AFF_FPU40)) ? "f" : "");

	if (dry)
	{
		/* Nothing of Emu68 or the VideoCore here: the texts are fixed, the values come from Stats_Update() */

		strcpy(stats->RPiModel,    "DRY RUN");
		strcpy(stats->Emu68Id,     "Emu68 dry run (21.12.2026)");
		strcpy(stats->ClockRate,   "2.8 GHz");
		strcpy(stats->Voltage,     "1015.8 mV");
		strcpy(stats->Temperature, "? C");
		strcpy(stats->BootTime,    "00 secs");
		strcpy(stats->Power,       "4.81");
		strcpy(stats->PowerMin,    "/4.62");

		stats->Max68k = stats->MaxArm = stats->MaxMiss = 100;

		return;
	}

	/* DeviceTree: the Emu68 id string, without its $VER: tag and what follows its version */

	if (GetPropStr(Scratch, "/emu68", "idstring"))
	{
		STRPTR date;
		ULONG  len;

		s = strstr(Scratch, "$VER:");
		s = s ? s + 5 : Scratch;

		while (*s == ' ')
			s++;

		/* The version and the date of the build, "Emu68 1.1.0-beta.2 (20.12.2026)": what follows is dropped */

		if ((date = strstr(s, " (")) && (date = strchr(date, ')')))
			len = date + 1 - s;
		else
			len = strlen(s);

		if (len > sizeof(stats->Emu68Id) - 1)
			len = sizeof(stats->Emu68Id) - 1;

		memcpy(stats->Emu68Id, s, len);
		stats->Emu68Id[len] = 0;
	}

	/* The model: the Pi 5 family says it in the DeviceTree, the others by the revision code of the MailBox */

	strcpy(stats->RPiModel, "RPi?");

	stats->Bcm2712 = IsBcm2712();
	stats->HasIdle = (Supervisor((ULONG (*)())ProbeCntIdle) != 0);

	if (stats->Bcm2712)
	{
		strcpy(stats->RPiModel, Bcm2712Model());
	}
	else if (mbox_get_board_revision(&a))
	{
		a = (a >> 4) & 0xFF;

		if (a < RPIMODEL_COUNT)
		{
			strcpy(stats->RPiModel, RPiModel[a]);
		}
	}

	strcpy(stats->ClockRate,   "? GHz");
	strcpy(stats->Temperature, "? C");
	strcpy(stats->Voltage,     "? mV");

	stats->Max68k = stats->MaxArm = stats->MaxMiss = 100;
}

/**********************************************************
 **
 ** The maxima and the history, once the MIPS of a refresh are known
 **
 **********************************************************/

STATIC VOID Push(struct Stats * stats)
{
	struct StatsColumn * col;

	if (stats->MipsRatio > 100) stats->MipsRatio = 100;
	if (stats->MipsRatio > stats->MaxRatio) stats->MaxRatio = stats->MipsRatio;

	if (stats->Mips68k > stats->Max68k)   stats->Max68k   = stats->Mips68k;
	if (stats->MipsArm > stats->MaxArm)   stats->MaxArm   = stats->MipsArm;
	if (stats->JitMiss > stats->MaxMiss)  stats->MaxMiss  = stats->JitMiss;

	if (stats->Max68k   < 1) stats->Max68k   = 1;
	if (stats->MaxArm   < 1) stats->MaxArm   = 1;
	if (stats->MaxMiss  < 1) stats->MaxMiss  = 1;

	/* The history: one more column */

	stats->HistoryHead = (stats->HistoryHead + 1) % STATS_HISTORY;

	col = &stats->History[stats->HistoryHead];
	col->Mips68k = stats->Mips68k;
	col->Max68k  = stats->Max68k;
	col->MipsArm = stats->MipsArm;
	col->MaxArm  = stats->MaxArm;

	if (stats->HistoryCount < STATS_HISTORY)
	{
		stats->HistoryCount++;
	}
}

/**********************************************************
 **
 ** A dry run: triangle waves of different periods move every element of the meter
 **
 **********************************************************/

/* 0..amp..0 over 'period' steps */

STATIC ULONG Wave(ULONG t, ULONG period, ULONG amp)
{
	ULONG p = t % period, half = period / 2;

	return ((p < half ? p : period - p) * amp / half);
}

STATIC VOID UpdateDry(struct Stats * stats)
{
	ULONG t = stats->DryTick++;

	stats->Mips68k   = Wave(t, 60, 400);
	stats->MipsArm   = 1500 + Wave(t, 37, 1500);
	stats->MipsRatio = (stats->Mips68k * 100) / stats->MipsArm;
	stats->JitMiss   = Wave(t, 23, 5000);

	stats->TemperatureTenths = 300 + Wave(t, 120, 450);
	sprintf(stats->Temperature, "%2lu.%lu C", stats->TemperatureTenths / 10, stats->TemperatureTenths % 10);

	FormatBootTime(stats->BootTime, t / 2);

	/* The flags of the status bar: each one goes off in turn, to see both of its colours */

	stats->CpuCacr         = ((t / 8)  % 2 ? 0 : (1UL << 15)) | ((t / 12) % 2 ? 0 : (1UL << 31));
	stats->CpuVbr          = (t / 6)  % 2;

	strcpy(stats->Throttle, (t / 16) % 2 ? "THROTTLE" : "");
	stats->PowerLow        = ((t / 20) % 2) != 0;
	stats->PowerMinLow     = ((t / 30) % 2) != 0;

	Push(stats);
}

/**********************************************************
 **
 ** 64-bit counters, read in two halves
 **
 ** The cycle counter of the ARM (PMCCNTR) runs at the clock of the core:
 ** 2.8 GHz wraps its low 32 bits in 1.5 s, so a refresh of 2 seconds
 ** measured with the low halves alone would lose a whole turn. The deltas
 ** are 64-bit, and any refresh period gives the right MIPS.
 **
 **********************************************************/

struct Counter64
{
	ULONG hi;
	ULONG lo;
};

/* A delta of two 64-bit values (the borrow of the low half goes to the high one) */

STATIC VOID Delta64(struct Counter64 * d, ULONG hi, ULONG lo, ULONG oldHi, ULONG oldLo)
{
	d->lo = lo - oldLo;
	d->hi = hi - oldHi - (lo < oldLo ? 1 : 0);
}

/* A count over microseconds: an event rate per microsecond (MHz). 0 when it does not fit 32 bits. */

STATIC ULONG PerMicro(const struct Counter64 * d, ULONG us)
{
	if (us == 0 || d->hi >= us)
		return (0);

	if (d->hi == 0)
		return (d->lo / us);

	return (Div64(d->lo, d->hi, us));
}

/**********************************************************
 **
 ** Stats_Update()
 **
 ** One refresh: the counters of Emu68 give the MIPS of the 68k and of the ARM
 ** since the last one, and the JIT cache misses. What the VideoCore answers
 ** (clock, temperature, voltage) changes slowly and costs a mailbox transaction
 ** (the 68k waits for the firmware): it is read once a second at most, whatever
 ** the refresh period is.
 **
 **********************************************************/

#define SLOW_PERIOD_US (1000000UL)

/* The 5 V turn red below this: a margin above the 4.63 V at which the firmware flags an under-voltage (C:Pi5Diag) */

#define POWER_LOW_MV   (4750UL)

/**********************************************************
 **
 ** The clock of the ARM core, without the VideoCore and without a wait
 **
 ** The cycle counter (PMCCNTR) stops while the core sleeps, and Emu68 counts
 ** the time the 68k spends asleep: cycles / (time - time asleep) is the clock.
 ** Both are deltas of counters read at every refresh anyway. On an idle
 ** machine the time awake of one refresh is too short to divide by: it is
 ** added up until it reaches CLOCK_AWAKE_DIVISOR of a second.
 **
 **********************************************************/

#define CLOCK_AWAKE_DIVISOR (200UL)   /* 5 ms awake */

STATIC VOID ClockAdd(struct Stats * stats, const struct Counter64 * cycles, ULONG ticks, ULONG idle, ULONG frq)
{
	ULONG lo = stats->ClockCycles + cycles->lo;

	stats->ClockCyclesHi += cycles->hi + (lo < stats->ClockCycles ? 1 : 0);
	stats->ClockCycles    = lo;
	stats->ClockAwake    += (idle < ticks) ? ticks - idle : 0;

	if (stats->ClockAwake >= frq / CLOCK_AWAKE_DIVISOR)
	{
		struct Counter64 c;
		ULONG mhz;

		c.hi = stats->ClockCyclesHi;
		c.lo = stats->ClockCycles;

		/* cycles per microsecond awake: MHz */

		if (mhz = PerMicro(&c, stats->ClockAwake / (frq / 1000000)))
		{
			ULONG t = (mhz + 50) / 100;

			sprintf(stats->ClockRate, "%lu.%lu GHz", t / 10, t % 10);
		}

		stats->ClockCyclesHi = stats->ClockCycles = stats->ClockAwake = 0;
	}
}

VOID Stats_Update(struct Stats * stats)
{
	ULONG a, b, c, d;
	APTR  oldSysStack;
	ULONG hi68, lo68, hiArm, loArm, loVal, loIdle = 0, hiTmp, cnt_frq, jit_cmiss, usPerTick, elapsed;

	if (stats->Dry)
	{
		UpdateDry(stats);
		return;
	}

	/* The registers and the counters, in one visit to the supervisor state. Each 64-bit counter is read in
	   two halves: the high one again, a carry from the low half between the two reads would add 2^32. */

	if (!(oldSysStack = SuperState()))
	{
		return;
	}

	stats->CpuCacr         = GetCACR();
	stats->CpuVbr          = GetVBR();

	do { hi68  = GetCnt68kHi(); lo68  = GetCnt68kLo(); hiTmp = GetCnt68kHi(); } while (hi68  != hiTmp);
	do { hiArm = GetCntArmHi(); loArm = GetCntArmLo(); hiTmp = GetCntArmHi(); } while (hiArm != hiTmp);

	cnt_frq   = GetCntFreq();
	loVal     = GetCntValLo();
	jit_cmiss = GetJitCMiss();

	if (stats->HasIdle)
		loIdle = GetCntIdleLo();

	UserState(oldSysStack);

	usPerTick = cnt_frq / 1000000;
	elapsed   = usPerTick ? (loVal - stats->OldVal) / usPerTick : 0;  /* microseconds since the last refresh */

	/* The VideoCore, once a second */

	stats->SlowElapsed += elapsed;

	if (stats->SlowDue || stats->SlowElapsed >= SLOW_PERIOD_US)
	{
		stats->SlowDue     = FALSE;
		stats->SlowElapsed = 0;

		/* The ARM clock: from the counters where Emu68 counts the idle time (see below), else the MailBox
		   (id 3, its measured rate: what Emu68 sets at boot) */

		if (!stats->HasIdle)
		{
			if (mbox_get_clock_rate(3, &a, &b, &c, &d))
				FormatGHz(stats->ClockRate, b);
			else
				strcpy(stats->ClockRate, "? GHz");
		}

		/* The temperature, in tenths of a degree: from the sensor when the DeviceTree gives it, else from the MailBox */

		if (thermal_read(&a) || (!stats->Bcm2712 && mbox_get_temperature(0, &a, &b)))
		{
			stats->TemperatureTenths = (a + 50) / 100;
			sprintf(stats->Temperature, "%2lu.%lu C", stats->TemperatureTenths / 10, stats->TemperatureTenths % 10);
		}
		else
		{
			stats->TemperatureTenths = 0;
			strcpy(stats->Temperature, "? C");
		}

		/* The voltages. The Pi 5 family: one request to the PMIC gives the core voltage and the 5 V that
		   reach the board (in micro-volts). Elsewhere the MailBox gives the core voltage (in µV in the reply) */

		if (stats->Bcm2712)
		{
			struct PmicAdc adc = { 0, 0, 0, 0, 0 };

			if (mbox_pmic_read_adc(&adc) && adc.CoreUv)
				sprintf(stats->Voltage, "%lu.%lu mV", adc.CoreUv / 1000, (adc.CoreUv % 1000) / 100);
			else
				strcpy(stats->Voltage, "? mV");

			if (adc.Ext5vUv)
			{
				a = adc.Ext5vUv / 1000;   /* millivolts */

				if (stats->PowerMinMv == 0 || a < stats->PowerMinMv)
					stats->PowerMinMv = a;

				sprintf(stats->Power,    "%lu.%02lu",  a / 1000, (a % 1000) / 10);
				sprintf(stats->PowerMin, "/%lu.%02lu", stats->PowerMinMv / 1000, (stats->PowerMinMv % 1000) / 10);
				stats->PowerLow    = (a < POWER_LOW_MV);
				stats->PowerMinLow = (stats->PowerMinMv < POWER_LOW_MV);
			}
			else
			{
				stats->Power[0]    = 0;
				stats->PowerMin[0] = 0;
				stats->PowerLow    = FALSE;
				stats->PowerMinLow = FALSE;
			}
		}
		else if (mbox_get_voltage(VOLTAGE_ID_CORE, &a, &b, &c))
			sprintf(stats->Voltage, "%lu.%lu mV", a / 1000, (a % 1000) / 100);
		else
			strcpy(stats->Voltage, "? mV");

		/* What the firmware says of the throttling, now (the low bits; the high ones are 'since boot') */

		stats->Throttle[0] = 0;

		if (mbox_get_throttled(&a))
		{
			if (a & 0x1)
				strcpy(stats->Throttle, "UNDERVOLT");
			else if (a & 0xE)
				strcpy(stats->Throttle, "THROTTLE");
		}

		FormatBootTime(stats->BootTime, GetEmu68Seconds());
	}

	/* The counters: the first pass only takes the reference values */

	if (stats->Primed && usPerTick != 0 && elapsed != 0)
	{
		struct Counter64 d68, dArm;
		ULONG delta_miss = jit_cmiss - stats->OldMiss;

		Delta64(&d68,  hi68,  lo68,  stats->Old68kHi, stats->Old68k);
		Delta64(&dArm, hiArm, loArm, stats->OldArmHi, stats->OldArm);

		stats->Mips68k   = PerMicro(&d68,  elapsed);
		stats->MipsArm   = PerMicro(&dArm, elapsed);
		stats->MipsRatio = stats->MipsArm ? (stats->Mips68k * 100) / stats->MipsArm : 0;
		stats->JitMiss   = (delta_miss * 1000) / (elapsed / 1000 + 1);  /* misses per second */

		if (stats->HasIdle)
			ClockAdd(stats, &dArm, loVal - stats->OldVal, loIdle - stats->OldIdle, cnt_frq);

		Push(stats);
	}

	stats->OldIdle  = loIdle;
	stats->Old68kHi = hi68;
	stats->Old68k   = lo68;
	stats->OldArmHi = hiArm;
	stats->OldArm   = loArm;
	stats->OldVal   = loVal;
	stats->OldMiss  = jit_cmiss;
	stats->Primed   = (loArm != 0 && lo68 != 0);
}

VOID Stats_Rearm(struct Stats * stats)
{
	stats->Primed  = FALSE;
	stats->SlowDue = TRUE;
	stats->ClockCyclesHi = stats->ClockCycles = stats->ClockAwake = 0;
}

VOID Stats_ResetMax(struct Stats * stats)
{
	stats->Max68k = (stats->Mips68k > 1) ? stats->Mips68k : 1;
	stats->MaxArm = (stats->MipsArm > 1) ? stats->MipsArm : 1;
	stats->MaxRatio = stats->MipsRatio;
	stats->PowerMinMv = 0;   /* read again at the next reading of the PMIC */
}
