/**********************************************************
 **
 ** The counters of the PowerPC JIT
 **
 ** Emu68 gives the counters of its PowerPC core to PowerPC
 ** code only (mfspr): a small PowerPC routine reads them
 ** (PpcCounters.S), run with RunPPC() of powerpc.library.
 ** RunPPC() waits for its turn when another program keeps
 ** the PowerPC core busy, for seconds at times, and for
 ** ever when the core is lost: a process of its own makes
 ** the calls, the meter only reads the last two samples.
 **
 ** The same code as in EmuControl (src/ppc.c): a fix in one
 ** is a fix in the other.
 **
 **********************************************************/

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <dos/dos.h>
#include <dos/dostags.h>

#include <proto/dos.h>
#include <proto/exec.h>
#include <inline/macros.h>

#include "Ppc.h"
#include "PpcCounters.h"

/**********************************************************
 **
 ** The part of powerpc.library that is used here
 ** (powerpc/powerpc.h and inline/powerpc.h of
 ** https://github.com/michalsc/powerpc.library)
 **
 **********************************************************/

struct PPCArgs
{
	APTR  PP_Code;
	LONG  PP_Offset;
	ULONG PP_Flags;
	APTR  PP_Stack;
	ULONG PP_StackSize;
	ULONG PP_Regs[15];
	ULONG PP_FRegs[16];   /* DOUBLE PP_FRegs[8] */
};

#define PPF_LINEAR    (1L << 1)   /* PP_Regs[0..6] are passed in r3-r9 */
#define PPERR_SUCCESS (0)

#define RunPPC(args) \
	LP1(0x1e, LONG, RunPPC, struct PPCArgs *, args, a0, , PowerPCBase)
#define AllocVec32(size, attributes) \
	LP2(0x36, APTR, AllocVec32, ULONG, size, d0, ULONG, attributes, d1, , PowerPCBase)
#define FreeVec32(memory) \
	LP1NR(0x3c, FreeVec32, APTR, memory, a1, , PowerPCBase)

/**********************************************************
 **
 ** Defines
 **
 **********************************************************/

#define PPC_NAME        "Emu68Meter PPC reader"
#define PPC_PRIORITY    (0)     /* below 0 it gets no time while a 68k program computes: the gauge stays empty */
#define PPC_STACK       (8192)
#define PPC_TICKS       (25)    /* 0.5 s between two samples */
#define PPC_RETRY_TICKS (250)   /* 5 s before a failed call is tried again */
#define PPC_RETRY_COUNT (3)     /* failed calls in a row before giving up */
#define PPC_PAUSE_TICKS (5)     /* the reader looks at PpcQuit this often */

/**********************************************************
 **
 ** Globals
 **
 **********************************************************/

STATIC struct Library * PowerPCBase = NULL;
STATIC APTR PpcCode = NULL;
STATIC struct PpcSample * PpcShared = NULL;

STATIC struct PpcSample PpcSamples[2];   /* the one before and the last one, under Forbid() */
STATIC ULONG PpcCount = 0;               /* how many of them are there */
STATIC ULONG PpcSeq   = 0;               /* moves with each new sample */

STATIC volatile BOOL PpcRunning = FALSE;
STATIC volatile BOOL PpcQuit    = FALSE;

/**********************************************************
 **
 ** Delay() that ends early when the reader is told to quit
 **
 **********************************************************/

STATIC VOID Pause(ULONG ticks)
{
	while (ticks != 0 && !PpcQuit)
	{
		ULONG step = ticks < PPC_PAUSE_TICKS ? ticks : PPC_PAUSE_TICKS;

		Delay(step);
		ticks -= step;
	}
}

/**********************************************************
 **
 ** The process. It takes no signal: RunPPC() passes the
 ** signals of its caller on to the PowerPC task, one sent
 ** here could be lost
 **
 **********************************************************/

STATIC VOID PpcEntry(VOID)
{
	struct PPCArgs args;
	ULONG * p = (ULONG *)&args;
	ULONG i, failures = 0;
	BOOL answered = FALSE;

	for (i = 0; i < sizeof(args) / sizeof(ULONG); i++)
		p[i] = 0;

	args.PP_Code    = PpcCode;
	args.PP_Flags   = PPF_LINEAR;
	args.PP_Regs[0] = (ULONG)PpcShared;

	while (!PpcQuit)
	{
		if (RunPPC(&args) == PPERR_SUCCESS)
		{
			Forbid();
			PpcSamples[0] = PpcSamples[1];
			CopyMem(PpcShared, &PpcSamples[1], sizeof(PpcSamples[1]));
			if (PpcCount < 2)
				PpcCount++;
			PpcSeq++;
			Permit();

			answered = TRUE;
			failures = 0;

			Pause(PPC_TICKS);
		}
		else
		{
			/* No PowerPC task, or it crashed; powerpc.library starts a new one at the next call. A first
			   call that fails is not tried again: the routine itself is what this Emu68 refuses. The
			   counters of a new PowerPC start from zero: the samples taken so far go */

			Forbid();
			PpcCount = 0;
			Permit();

			if (!answered || ++failures == PPC_RETRY_COUNT)
				break;

			Pause(PPC_RETRY_TICKS);
		}
	}

	/* Forbid() lasts until this process is gone: Ppc_Stop() may then free what it used */

	Forbid();
	PpcRunning = FALSE;
}

/**********************************************************
 **
 ** Ppc_Start()
 **
 **********************************************************/

BOOL Ppc_Start(VOID)
{
	if (PowerPCBase != NULL)
		return (TRUE);

	if ((PowerPCBase = OpenLibrary("powerpc.library", 0)) == NULL)
		return (FALSE);

	PpcCode   = AllocVec32(sizeof(ppc_counters), MEMF_PUBLIC | MEMF_CLEAR);
	PpcShared = AllocVec32(sizeof(struct PpcSample), MEMF_PUBLIC | MEMF_CLEAR);

	/* PowerPC code that is not on a multiple of 4 takes the core away */

	if (PpcCode != NULL && PpcShared != NULL && ((ULONG)PpcCode & 3) == 0)
	{
		CopyMem((APTR)ppc_counters, PpcCode, sizeof(ppc_counters));
		CacheClearU();

		PpcCount   = 0;
		PpcSeq     = 0;
		PpcQuit    = FALSE;
		PpcRunning = TRUE;

		if (CreateNewProcTags(
			NP_Entry,     (ULONG)PpcEntry,
			NP_Name,      (ULONG)PPC_NAME,
			NP_Priority,  PPC_PRIORITY,
			NP_StackSize, PPC_STACK,
			NP_Input,     0,
			NP_Output,    0,
			NP_CopyVars,  FALSE,
			TAG_END) != NULL)
		{
			return (TRUE);
		}

		PpcRunning = FALSE;
	}

	Ppc_Stop();

	return (FALSE);
}

/**********************************************************
 **
 ** Ppc_Stop()
 **
 ** Waits for the reading process, so for the RunPPC() it
 ** may be in: call it once the window is closed
 **
 **********************************************************/

VOID Ppc_Stop(VOID)
{
	if (PowerPCBase == NULL)
		return;

	PpcQuit = TRUE;

	while (PpcRunning)
		Delay(2);

	if (PpcShared != NULL)
		FreeVec32(PpcShared);

	if (PpcCode != NULL)
		FreeVec32(PpcCode);

	PpcShared = NULL;
	PpcCode   = NULL;

	CloseLibrary(PowerPCBase);
	PowerPCBase = NULL;
}

/**********************************************************
 **
 ** Ppc_GetSamples()
 **
 ** PPC_SILENT here is a reader that has ended: the PowerPC
 ** never answered, or failed too often. The caller tells a
 ** last sample that is too old by its time
 **
 **********************************************************/

LONG Ppc_GetSamples(struct PpcSample * old, struct PpcSample * now, BOOL * fresh)
{
	STATIC ULONG seenSeq = 0;
	ULONG count, seq;

	Forbid();
	*old  = PpcSamples[0];
	*now  = PpcSamples[1];
	count = PpcCount;
	seq   = PpcSeq;
	Permit();

	*fresh  = (seq != seenSeq);
	seenSeq = seq;

	if (!PpcRunning)
		return (PPC_SILENT);

	if (count < 2 || now->Frequency == 0)
		return (PPC_PENDING);

	return (PPC_VALID);
}
