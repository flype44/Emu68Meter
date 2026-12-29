#ifndef ASSEMBLY_H
#define ASSEMBLY_H

#include <exec/types.h>
#include <SDI_compiler.h>

ULONG ASM Div64(
	REG(d0, ULONG a), 
	REG(d1, ULONG b), 
	REG(d2, ULONG c));

ULONG ASM GetChipId(VOID);
ULONG ASM GetDeniseId(VOID);
ULONG ASM GetPaulaId(VOID);

ULONG ASM GetCPURate(VOID);
ULONG ASM GetFPURate(VOID);
ULONG ASM GetCACR(VOID);
ULONG ASM GetVBR(VOID);
ULONG ASM GetCntFreq(VOID);
ULONG ASM GetCntValLo(VOID);
ULONG ASM GetCntValHi(VOID);
ULONG ASM GetCnt68kLo(VOID);
ULONG ASM GetCnt68kHi(VOID);
ULONG ASM GetCntArmLo(VOID);
ULONG ASM GetCntArmHi(VOID);
ULONG ASM GetCntIdleLo(VOID);   /* only where ProbeCntIdle() said 1 */
ULONG ASM GetCntIdleHi(VOID);
ULONG ASM ProbeCntIdle(VOID);   /* through Supervisor() */

ULONG ASM GetJitSize(VOID);
ULONG ASM GetJitFree(VOID);
ULONG ASM GetJitCount(VOID);
ULONG ASM GetJitSfThreshold(VOID);
ULONG ASM GetJitCtrl(VOID);
ULONG ASM GetJitCMiss(VOID);
ULONG ASM GetJitSlowdownChip(VOID);
ULONG ASM GetDbgCtrl(VOID);
ULONG ASM GetDbgAddrLo(VOID);
ULONG ASM GetDbgAddrHi(VOID);

ULONG ASM LE32(REG(d0, ULONG a));

LONG ASM MemCmp(
	REG(a0, CONST_APTR a),
	REG(a1, CONST_APTR b),
	REG(d0, ULONG length));

STRPTR ASM MemSet(
	REG(a0, APTR to),
	REG(d0, UBYTE value),
	REG(d1, ULONG length));

VOID ASM Nop(VOID);

STRPTR ASM StrCpy(
	REG(a0, STRPTR to),
	REG(a1, CONST_STRPTR from));

ULONG ASM StrLen(
	REG(a0, CONST_STRPTR s));

STRPTR ASM StrStr(
	REG(a0, STRPTR haystack),
	REG(a1, STRPTR needle));

#endif
