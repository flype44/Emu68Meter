#ifndef STATS_H
#define STATS_H

#include <exec/types.h>

/* What the meter shows, read from Emu68 and from the VideoCore, apart from how it is drawn */

#define STATS_HISTORY (256)  /* the columns of the history that are kept: more than the widest skin shows */

struct StatsColumn
{
	ULONG Mips68k;
	ULONG Max68k;   /* the maximum of the 68k when this column was added: it is the scale of the column */
	ULONG MipsArm;
	ULONG MaxArm;
};

struct Stats
{
	/* Read once */

	UBYTE CpuModel [32];   /* "MC68040f" */
	UBYTE RPiModel [32];   /* "RPiCM5L"  */
	UBYTE Emu68Id  [128];  /* "Emu68 1.1.0-beta.2" */
	BOOL  Is2Slot;

	/* Read at every refresh */

	UBYTE ClockRate   [24];  /* "2.8 GHz"   */
	UBYTE Temperature [24];  /* "30.7 C"    */
	UBYTE Voltage     [24];  /* "1015.8 mV" */
	UBYTE BootTime    [24];  /* "5h01m57s"  */
	ULONG TemperatureTenths;
	ULONG CpuCacr;
	ULONG CpuVbr;
	ULONG JitCtrl;
	ULONG JitSlowdownChip;

	/* The counters of Emu68, since the last refresh */

	ULONG Mips68k;
	ULONG MipsArm;
	ULONG MipsRatio;         /* 68k MIPS in percent of the ARM MIPS */
	ULONG JitMiss;           /* JIT cache misses per second */
	ULONG Max68k;
	ULONG MaxArm;
	ULONG MaxMiss;

	struct StatsColumn History[STATS_HISTORY];  /* a ring: the newest column is at HistoryHead */
	ULONG HistoryHead;
	ULONG HistoryCount;

	/* A dry run (no Emu68, no VideoCore: a machine where the program is tested): invented values */
	
	BOOL  Dry;
	ULONG DryTick;
	
	/* The values of the last reading, the reference of the next one */

	BOOL  Primed;
	ULONG Old68kHi;      /* the 64-bit counters of the 68k and of the ARM, in two halves */
	ULONG Old68k;
	ULONG OldArmHi;
	ULONG OldArm;
	ULONG OldVal;        /* the time counter, low half */
	ULONG OldMiss;
	
	/* What the VideoCore answers is read once a second at most */
	
	BOOL  SlowDue;
	ULONG SlowElapsed;   /* microseconds since it was read */
};

/* Reads what is read once: the CPU, the Raspberry Pi, Emu68. 'dry': nothing is read from Emu68 or the VideoCore,
   the values are invented (waves, fixed texts) to see the whole meter move on any machine. */
VOID Stats_Init(struct Stats * stats, BOOL dry);

/* A refresh: the mailbox, the registers and the counters. */
VOID Stats_Update(struct Stats * stats);

/* The next refresh only takes reference values (after the meter was hidden) */
VOID Stats_Rearm(struct Stats * stats);

/* Forget the maxima: the gauges start again from the present load */
VOID Stats_ResetMax(struct Stats * stats);

#endif /* STATS_H */
