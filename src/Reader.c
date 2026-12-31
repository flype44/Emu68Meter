/**********************************************************
 **
 ** The reader: a process of its own asks the VideoCore
 **
 ** A request to the mailbox waits for the firmware, and
 ** mailbox.resource waits in a loop. In the process that
 ** draws, that wait would hold the interface. Here it has
 ** the priority of the programs, 0, and shares the processor
 ** with them: below (-1) it was never run while one of them
 ** computed, and the values stood still.
 **
 ** One request a second, on every board, and never two at
 ** the same moment: the values the VideoCore gives change
 ** slowly, a request holds the lock of mailbox.resource
 ** while other programs wait for it, and the mailbox of the
 ** Pi 5 family answers in 885 us where a Pi 400 takes 26
 ** (measured with mailbox.resource, which waits in a loop
 ** there).
 **
 ** A round is READER_SLOTS requests, eight seconds:
 **
 **   0 temperature   4 temperature
 **   1 voltages      5 voltages
 **   2 temperature   6 temperature
 **   3 throttling    7 ARM clock, or throttling
 **
 ** The temperature is asked every two seconds, the voltages
 ** and the throttling every four. The ARM clock is asked
 ** only when Emu68 does not count the idle time (Stats.c
 ** tells it from the counters otherwise): every eight
 ** seconds, and the throttling takes its place when it is
 ** not needed.
 **
 ** The process wakes up every READER_TICKS, to end without
 ** delay when it is told to, and asks every READER_PASSES
 ** times.
 **
 ** Nothing is asked while the meter is not refreshed
 ** (hidden, inactive): Stats_Update() sets Demand, a pass
 ** takes one from it.
 **
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <exec/types.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dostags.h>

#include <proto/dos.h>
#include <proto/exec.h>

#include "MailBox.h"
#include "Reader.h"

/**********************************************************
 **
 ** Defines
 **
 **********************************************************/

#define READER_NAME     "Emu68Meter reader"
#define READER_PRIORITY (0)
#define READER_STACK    (16384)
#define READER_TICKS    (5)      /* 100 ms between two passes */
#define READER_PASSES   (10)     /* passes between two requests: a second */
#define READER_SLOTS    (8)      /* requests in a round: eight seconds */

/* The 5 V turn red below this: a margin above the 4.63 V at which the firmware flags an under-voltage (C:Pi5Diag) */

#define POWER_LOW_MV    (4750UL)

/**********************************************************
 **
 ** Globals
 **
 **********************************************************/

STATIC struct Stats * ReaderStats  = NULL;
STATIC struct Task  * ReaderParent = NULL;
STATIC struct Process * ReaderProc = NULL;
STATIC LONG           ReaderSignal = -1;
STATIC volatile BOOL  ReaderQuit   = FALSE;

/**********************************************************
 **
 ** A text of the meter changes in one piece: the process
 ** that draws never sees half of the old one and half of
 ** the new one
 **
 **********************************************************/

STATIC VOID Publish(UBYTE * to, CONST_STRPTR text)
{
	Forbid();
	strcpy(to, text);
	Permit();
}

/**********************************************************
 **
 ** The temperature, in tenths of a degree: the MailBox gives
 ** it on every board (in thousandths)
 **
 **********************************************************/

STATIC VOID ReadTemperature(struct Stats * stats)
{
	UBYTE text[24];
	ULONG a, b, tenths = 0;

	if (mbox_get_temperature(0, &a, &b))
	{
		tenths = (a + 50) / 100;
		sprintf(text, "%2lu.%lu C", tenths / 10, tenths % 10);
	}
	else
	{
		strcpy(text, "? C");
	}

	stats->TemperatureTenths = tenths;
	Publish(stats->Temperature, text);
}

/**********************************************************
 **
 ** The voltages. The Pi 5 family: one request to the PMIC
 ** gives the core voltage and the 5 V that reach the board
 ** (in micro-volts). Elsewhere the MailBox gives the core
 ** voltage (in micro-volts in the reply)
 **
 **********************************************************/

STATIC VOID ReadVoltage(struct Stats * stats)
{
	UBYTE text[24], min[24];
	ULONG a, b, c;

	if (stats->Bcm2712)
	{
		struct PmicAdc adc = { 0, 0, 0, 0, 0 };

		if (mbox_pmic_read_adc(&adc) && adc.CoreUv)
			sprintf(text, "%lu.%lu mV", adc.CoreUv / 1000, (adc.CoreUv % 1000) / 100);
		else
			strcpy(text, "? mV");

		Publish(stats->Voltage, text);

		if (adc.Ext5vUv)
		{
			a = adc.Ext5vUv / 1000;   /* millivolts */

			/* Stats_ResetMax() clears PowerMinMv from the other process: a lowest value lost to it comes back with the next reading */

			b = stats->PowerMinMv;

			if (b == 0 || a < b)
				stats->PowerMinMv = b = a;

			sprintf(text, "%lu.%02lu",  a / 1000, (a % 1000) / 10);
			sprintf(min,  "/%lu.%02lu", b / 1000, (b % 1000) / 10);

			Forbid();
			strcpy(stats->Power, text);
			strcpy(stats->PowerMin, min);
			stats->PowerLow    = (a < POWER_LOW_MV);
			stats->PowerMinLow = (b < POWER_LOW_MV);
			Permit();
		}
		else
		{
			Forbid();
			stats->Power[0]    = 0;
			stats->PowerMin[0] = 0;
			stats->PowerLow    = FALSE;
			stats->PowerMinLow = FALSE;
			Permit();
		}
	}
	else
	{
		if (mbox_get_voltage(VOLTAGE_ID_CORE, &a, &b, &c))
			sprintf(text, "%lu.%lu mV", a / 1000, (a % 1000) / 100);
		else
			strcpy(text, "? mV");

		Publish(stats->Voltage, text);
	}
}

/**********************************************************
 **
 ** What the firmware says of the throttling, now (the low
 ** bits; the high ones are 'since boot')
 **
 **********************************************************/

STATIC VOID ReadThrottle(struct Stats * stats)
{
	CONST_STRPTR text = "";
	ULONG a;

	if (mbox_get_throttled(&a))
	{
		if (a & 0x1)
			text = "UNDERVOLT";
		else if (a & 0xE)
			text = "THROTTLE";
	}

	Publish(stats->Throttle, text);
}

/**********************************************************
 **
 ** The ARM clock, for an Emu68 that does not count the idle
 ** time (Stats.c tells it from the counters otherwise): the
 ** MailBox, id 3, its measured rate
 **
 **********************************************************/

STATIC VOID ReadClock(struct Stats * stats)
{
	UBYTE text[24];
	ULONG a, b, c, d;

	if (stats->HasIdle)
		return;

	if (mbox_get_clock_rate(3, &a, &b, &c, &d))
	{
		ULONG t = (b + 50000000UL) / 100000000UL;

		sprintf(text, "%lu.%lu GHz", t / 10, t % 10);
	}
	else
	{
		strcpy(text, "? GHz");
	}

	Publish(stats->ClockRate, text);
}

/**********************************************************
 **
 ** The process
 **
 **********************************************************/

STATIC VOID ReaderEntry(VOID)
{
	struct Stats * stats = ReaderStats;
	ULONG pass = 0, slot = 0;

	while (!ReaderQuit)
	{
		if (stats->Demand)
		{
			stats->Demand--;

			/* One request, then READER_PASSES - 1 passes that ask nothing */

			if (pass == 0)
			{
				switch (slot)
				{
					case 0:
					case 2:
					case 4:
					case 6:
						ReadTemperature(stats);
						break;

					case 1:
					case 5:
						ReadVoltage(stats);
						break;

					case 3:
						ReadThrottle(stats);
						break;

					case 7:
						if (stats->HasIdle)
							ReadThrottle(stats);
						else
							ReadClock(stats);
						break;
				}

				slot = (slot + 1) % READER_SLOTS;
			}

			pass = (pass + 1) % READER_PASSES;
		}

		Delay(READER_TICKS);
	}

	/* Forbid() lasts until this process is gone: Reader_Stop() does not return while its code is still running */

	Forbid();
	Signal(ReaderParent, 1UL << ReaderSignal);
}

/**********************************************************
 **
 ** Reader_Start()
 **
 ** FALSE when the process could not be made: the values of
 ** the VideoCore then keep their "?"
 **
 **********************************************************/

BOOL Reader_Start(struct Stats * stats)
{
	if (ReaderProc == NULL && (ReaderSignal = AllocSignal(-1)) != -1)
	{
		ReaderStats  = stats;
		ReaderParent = FindTask(NULL);
		ReaderQuit   = FALSE;

		ReaderProc = CreateNewProcTags(
			NP_Entry,     (ULONG)ReaderEntry,
			NP_Name,      (ULONG)READER_NAME,
			NP_Priority,  READER_PRIORITY,
			NP_StackSize, READER_STACK,
			NP_Input,     0,
			NP_Output,    0,
			NP_CopyVars,  FALSE,
			TAG_END);

		if (ReaderProc == NULL)
		{
			FreeSignal(ReaderSignal);
			ReaderSignal = -1;
		}
	}

	return (ReaderProc != NULL);
}

/**********************************************************
 **
 ** Reader_Stop()
 **
 ** Waits for the process to end: as long as a request to
 ** the VideoCore it is in, and a pass, at most
 **
 **********************************************************/

VOID Reader_Stop(VOID)
{
	if (ReaderProc)
	{
		ReaderQuit = TRUE;
		Wait(1UL << ReaderSignal);

		FreeSignal(ReaderSignal);
		ReaderSignal = -1;
		ReaderProc   = NULL;
	}
}
