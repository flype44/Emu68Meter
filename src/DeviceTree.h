#ifndef DEVICETREE_HELPER_H
#define DEVICETREE_HELPER_H

/**********************************************************
 ** 
 ** Includes
 ** 
 **********************************************************/

#include <exec/exec.h>
#include <exec/types.h>

/**********************************************************
 **
 ** Defines
 **
 **********************************************************/

/* size of the buffer GetPropStr() fills */

#define PROPSTR_SIZE (4096)

/**********************************************************
 **
 ** Prototypes
 ** 
 **********************************************************/

LONG GetField(STRPTR str, STRPTR key, ULONG base);
APTR GetProp(STRPTR key, STRPTR property);
ULONG GetPropInt(STRPTR key, STRPTR property);
STRPTR GetPropStr(UBYTE * buffer, STRPTR key, STRPTR property);
CONST_APTR GetPropValueRecursive(APTR key, CONST_STRPTR property);
BOOL RootCompatible(CONST_STRPTR compatible);
BOOL IsBcm2712(VOID);
CONST_STRPTR Bcm2712Model(VOID);

#endif /* DEVICETREE_HELPER_H */
