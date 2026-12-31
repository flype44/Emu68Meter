#ifndef STATS_H
#define STATS_H

#include <exec/types.h>

/* What the meter shows, read from Emu68 and from the VideoCore, apart from how it is drawn */

#define STATS_DEMAND  (20)   /* passes of the reader after a refresh: two seconds, then it rests */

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
	UBYTE Emu68Id  [128];  /* "Emu68 1.1.0-beta.2 (20.12.2026)" */
	BOOL  Bcm2712;         /* the Pi 5 family: the model, the sensor and the PMIC are its own */
	BOOL  HasPpc;          /* powerpc.library is there and its reader runs: the PPC gauge lives */
	BOOL  HasIdle;         /* this Emu68 counts the time the 68k sleeps: the clock of the ARM is told without the VideoCore */

	/* Read at every refresh */

	UBYTE ClockRate   [24];  /* "2.8 GHz"   */
	UBYTE Temperature [24];  /* "30.7 C"    */
	UBYTE Voltage     [24];  /* "1015.8 mV" */
	UBYTE BootTime    [24];  /* "5h01m57s"  */
	UBYTE Power       [24];  /* "4.81" (volts): the 5 V that reach the board (the PMIC), empty when unknown */
	UBYTE PowerMin    [24];  /* "/4.74": the lowest of them since the start (or the last reset), empty when unknown */
	ULONG PowerMinMv;        /* the same, in millivolts, 0 = not read yet */
	BOOL  PowerMinLow;       /* the lowest went under the limit */
	BOOL  PowerLow;          /* below 4.75 V, a margin above the 4.63 V of the firmware under-voltage */
	UBYTE Throttle    [16];  /* "UNDERVOLT" or "THROTTLE" while the firmware says so, else empty */
	ULONG TemperatureTenths;
	ULONG CpuCacr;
	ULONG CpuVbr;

	/* The counters of Emu68, since the last refresh */

	ULONG Mips68k;
	ULONG MipsPpc;           /* of the last two samples of the PowerPC reader; 0 while it is silent */
	ULONG MipsArm;
	ULONG MipsRatio;         /* 68k MIPS in percent of the ARM MIPS */
	ULONG MaxRatio;          /* its peak */
	ULONG JitMiss;           /* JIT cache misses per second */
	ULONG Max68k;
	ULONG MaxPpc;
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
	ULONG OldIdle;       /* the idle time counter, low half */

	/* The clock of the ARM: cycles counted and time awake, added up until there is enough of it to divide */

	ULONG ClockCyclesHi;
	ULONG ClockCycles;
	ULONG ClockAwake;    /* ticks of the time counter */
	
	/* The passes the reader may still make (Reader.c): set at each refresh, it counts them down */

	volatile ULONG Demand;

	/* The time since the start is read once a second at most */
	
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
