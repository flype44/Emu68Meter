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
