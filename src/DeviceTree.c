/**********************************************************
 ** 
 ** DeviceTree Helper functions
 ** 
 **********************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dos/dos.h>
#include <exec/exec.h>

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/devicetree.h>

#include "Assembly.h"
#include "DeviceTree.h"

/**********************************************************
 ** 
 ** GetProp()
 ** 
 **********************************************************/

APTR GetProp(STRPTR key, STRPTR property)
{
	APTR p;
	
	if (p = DT_OpenKey(key))
	{
		return DT_FindProperty(p, property);
	}
	
	return (0);
}

/**********************************************************
 ** 
 ** GetPropInt()
 ** 
 **********************************************************/

ULONG GetPropInt(STRPTR key, STRPTR property)
{
	APTR bProperty;
	CONST_APTR bValue;
	
	if (bProperty = GetProp(key, property))
	{
		if (bValue = DT_GetPropValue(bProperty))
		{
			ULONG length = DT_GetPropLen(bProperty);
			
			if (length == 4)
			{
				return (*(ULONG *)bValue);
			}
			
			if (length == 8)
			{
				return (*(ULONG *)bValue);
			}
		}
	}
	
	return (0);
}

/**********************************************************
 ** 
 ** GetPropStr()
 ** 
 **********************************************************/

STRPTR GetPropStr(UBYTE * buffer, STRPTR key, STRPTR property)
{
	APTR bProperty;
	CONST_APTR bValue;
	
	if (bProperty = GetProp(key, property))
	{
		if (bValue = DT_GetPropValue(bProperty))
		{
			ULONG length = DT_GetPropLen(bProperty);

			/* The buffer holds PROPSTR_SIZE bytes: clip before copying,
			   a property can be longer, and has no NUL when it is a blob */

			if (length > PROPSTR_SIZE - 1)
			{
				length = PROPSTR_SIZE - 1;
			}

			CopyMem(bValue, buffer, length);
			buffer[length] = '\0';
			return (buffer);
		}
	}
	
	return (NULL);
}

/**********************************************************
 ** 
 ** GetPropValueRecursive()
 ** 
 **********************************************************/

CONST_APTR GetPropValueRecursive(APTR key, CONST_STRPTR property)
{
    do
    {
		APTR p;
		
		if (p = DT_FindProperty(key, property))
		{
			return DT_GetPropValue(p);
		}
		
		key = DT_GetParent(key);
		  
	} while (key);
	
	return NULL;
}

/**********************************************************
 **
 ** RootCompatible()
 **
 ** TRUE when the "compatible" string list of the root node
 ** has the string "compatible" in it
 **
 **********************************************************/

BOOL RootCompatible(CONST_STRPTR compatible)
{
	BOOL found = FALSE;
	APTR root = DT_OpenKey("/");

	if (root)
	{
		APTR prop = DT_FindProperty(root, "compatible");

		if (prop)
		{
			CONST_STRPTR s = DT_GetPropValue(prop);
			ULONG len = DT_GetPropLen(prop);
			ULONG i = 0;

			while (!found && i < len)
			{
				found = (strcmp(s + i, compatible) == 0);
				i += strlen(s + i) + 1;
			}
		}

		DT_CloseKey(root);
	}

	return (found);
}

/**********************************************************
 **
 ** IsBcm2712()
 **
 ** TRUE on the Pi 5 family. There the VideoCore mailbox is
 ** left alone as far as possible (mailbox.resource is never
 ** opened), and the DeviceTree says what it can.
 **
 **********************************************************/

BOOL IsBcm2712(VOID)
{
	return (RootCompatible("brcm,bcm2712"));
}

/**********************************************************
 **
 ** Bcm2712Model()
 **
 ** The name of the board, from the "compatible" of the root
 ** node (the revision code is a mailbox matter). A Compute
 ** Module 5 with or without eMMC is the same board here.
 **
 **********************************************************/

CONST_STRPTR Bcm2712Model(VOID)
{
	if (RootCompatible("raspberrypi,5-compute-module")) return ("RPiCM5");
	if (RootCompatible("raspberrypi,5-model-b"))        return ("RPi5");
	if (RootCompatible("raspberrypi,500"))              return ("Pi500");
	if (RootCompatible("raspberrypi,500-plus"))         return ("Pi500+");

	return ("RPi5?");
}

/**********************************************************
 **
 ** GetField()
 **
 **********************************************************/

LONG GetField(STRPTR str, STRPTR key, ULONG base)
{
	STRPTR p;
	
	if (p = StrStr(str, key))
	{
		return ((LONG)strtol(p + StrLen(key), NULL, base));
	}
	
	return (0L);
}

/**********************************************************
 ** 
 ** END OF FILE
 ** 
 **********************************************************/
