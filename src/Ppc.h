#ifndef PPC_H
#define PPC_H

#include <exec/types.h>

/* The counters of the PowerPC JIT of Emu68, read by a process of its own (see Ppc.c) */

/* Filled by the PowerPC routine: keep in step with PpcCounters.S */

struct PpcSample
{
	ULONG TimeHi;      /* time base (the counter of GetCntValLo()) */
	ULONG TimeLo;
	ULONG InsnHi;      /* PowerPC instructions executed */
	ULONG InsnLo;
	ULONG CycleHi;     /* ARM cycles of the PowerPC core */
	ULONG CycleLo;
	ULONG IdleHi;      /* time the PowerPC core spent idle, in ticks of the time base */
	ULONG IdleLo;
	ULONG Frequency;   /* ticks of the time base in a second */
};

/* What Ppc_GetSamples() returns */

#define PPC_PENDING (0)   /* no two samples yet */
#define PPC_VALID   (1)   /* 'old' and 'now' are filled in */
#define PPC_SILENT  (2)   /* the reader has ended: the PowerPC never answered, or failed too often */

/* FALSE when the PowerPC JIT is not there (powerpc.library is in the ROM of Emu68 only with ppc_enable) */
BOOL Ppc_Start(VOID);
VOID Ppc_Stop(VOID);

/* The last two samples; 'fresh' is TRUE when 'now' was not given before */
LONG Ppc_GetSamples(struct PpcSample * old, struct PpcSample * now, BOOL * fresh);

#endif /* PPC_H */
