/**********************************************************
 ** 
 ** Thermal Helper functions
 ** 
 ** The temperature of the SoC read from its sensor, with
 ** no message to the VideoCore, when the DeviceTree says
 ** where the m68k sees the sensor. Read only.
 ** 
 **********************************************************/

#include <string.h>

#include <exec/types.h>

#include <proto/exec.h>
#include <proto/devicetree.h>

#include "Assembly.h"
#include "DeviceTree.h"
#include "Thermal.h"

/**********************************************************
 ** 
 ** DEFINES
 ** 
 **********************************************************/

/* The sensor of the BCM2711 and of the BCM2712, as Linux reads it (bcm2711_thermal.c):
   a child of the AVS monitor, whose status register holds a 10 bit code */

#define THERMAL_COMPATIBLE   "brcm,bcm2711-thermal"
#define AVS_RO_TEMP_STATUS   (0x200)
#define AVS_TEMP_VALID       ((1UL << 16) | (1UL << 10))
#define AVS_TEMP_DATA        (0x3FFUL)

/* The windows of the SoC that Emu68 maps for the m68k, and the formula of the sensor */

#define THERMAL_WINDOWS      "/emu68/bcm2712-mmio"
#define THERMAL_ZONE         "/thermal-zones/cpu-thermal"

/**********************************************************
 ** 
 ** GLOBALS
 ** 
 **********************************************************/

/* m68k address of the status register, NULL until thermal_init() found it */

STATIC volatile ULONG * thermal_status = NULL;

/* millidegrees = thermal_slope * code + thermal_offset */

STATIC LONG thermal_slope  = 0;
STATIC LONG thermal_offset = 0;

extern APTR DeviceTreeBase;

/**********************************************************
 ** 
 ** thermal_compatible()
 ** 
 ** TRUE when "name" is one of the strings of the
 ** "compatible" property of the node
 ** 
 **********************************************************/

STATIC BOOL thermal_compatible(APTR key, CONST_STRPTR name)
{
	APTR prop = DT_FindProperty(key, "compatible");
	CONST_STRPTR s = prop ? (CONST_STRPTR)DT_GetPropValue(prop) : NULL;
	LONG left = prop ? (LONG)DT_GetPropLen(prop) : 0;
	
	while (s && left > 0)
	{
		LONG len = strlen(s) + 1;
		
		if (strcmp(s, name) == 0)
		{
			return (TRUE);
		}
		
		s += len;
		left -= len;
	}
	
	return (FALSE);
}

/**********************************************************
 ** 
 ** thermal_find()
 ** 
 ** The first node below "key" that is compatible with
 ** "name", or NULL
 ** 
 **********************************************************/

STATIC APTR thermal_find(APTR key, CONST_STRPTR name)
{
	APTR child = NULL;
	
	while (child = DT_GetChild(key, child))
	{
		APTR found = thermal_compatible(child, name) ? child : thermal_find(child, name);
		
		if (found)
		{
			return (found);
		}
	}
	
	return (NULL);
}

/**********************************************************
 ** 
 ** thermal_cells()
 ** 
 **********************************************************/

STATIC ULONG thermal_cells(APTR key, CONST_STRPTR name)
{
	APTR prop = DT_FindProperty(key, name);
	
	return ((prop && DT_GetPropLen(prop) >= 4) ? *(const ULONG *)DT_GetPropValue(prop) : 1);
}

/**********************************************************
 ** 
 ** thermal_init()
 ** 
 ** TRUE when the temperature can be read from the sensor.
 ** Everything comes from the DeviceTree:
 ** 
 ** 1. The sensor is the node compatible with
 **    "brcm,bcm2711-thermal". The "reg" of its parent, the
 **    AVS monitor, is an address on the bus of the soc
 **    node, which the "ranges" of that node turn into a
 **    CPU address (above 4 GB on the Pi 5 family).
 ** 
 ** 2. /emu68/bcm2712-mmio lists the windows Emu68 maps:
 **    the CPU address (two cells), the m68k address and
 **    the size. Without that node (an older Emu68, a Pi 3
 **    or a Pi 4) the sensor is not read here: the
 **    temperature stays a matter of the mailbox.
 ** 
 ** 3. The "coefficients" of /thermal-zones/cpu-thermal
 **    are the slope and the offset of the formula.
 ** 
 **********************************************************/

BOOL thermal_init(void)
{
	APTR root, sensor, monitor, soc, key, prop;
	
	if (thermal_status || !DeviceTreeBase || !(root = DT_OpenKey("/")))
	{
		return (thermal_status != NULL);
	}
	
	sensor  = thermal_find(root, THERMAL_COMPATIBLE);
	monitor = sensor  ? DT_GetParent(sensor)  : NULL;
	soc     = monitor ? DT_GetParent(monitor) : NULL;
	
	if (soc && (key = DT_OpenKey(THERMAL_ZONE)))
	{
		prop = DT_FindProperty(key, "coefficients");
		
		if (prop && DT_GetPropLen(prop) == 8)
		{
			const LONG * coefficients = DT_GetPropValue(prop);
			
			thermal_slope  = coefficients[0];
			thermal_offset = coefficients[1];
		}
		
		DT_CloseKey(key);
	}
	
	if (soc && thermal_slope != 0 && (key = DT_OpenKey(THERMAL_WINDOWS)))
	{
		APTR p_reg    = DT_FindProperty(monitor, "reg");
		APTR p_ranges = DT_FindProperty(soc, "ranges");
		ULONG bus_cells = thermal_cells(soc, "#address-cells");
		ULONG cpu_cells = thermal_cells(root, "#address-cells");
		
		if (p_reg && p_ranges && bus_cells == 1 && cpu_cells == 2 &&
			DT_GetPropLen(p_reg) >= 4 && DT_GetPropLen(p_ranges) >= 16)
		{
			const ULONG * reg    = DT_GetPropValue(p_reg);
			const ULONG * ranges = DT_GetPropValue(p_ranges);   /* bus, CPU high, CPU low, size */
			
			if (reg[0] >= ranges[0] && reg[0] - ranges[0] < ranges[3])
			{
				ULONG cpu_lo = reg[0] - ranges[0] + ranges[2];
				ULONG cpu_hi = ranges[1] + (cpu_lo < ranges[2] ? 1 : 0);
				
				prop = NULL;
				
				while (!thermal_status && (prop = DT_GetProperty(key, prop)))
				{
					const ULONG * w = DT_GetPropValue(prop);   /* CPU high, CPU low, m68k, size */
					
					if (DT_GetPropLen(prop) == 16 && w[0] == cpu_hi && cpu_lo >= w[1] &&
						cpu_lo - w[1] < w[3] && w[3] - (cpu_lo - w[1]) > AVS_RO_TEMP_STATUS + 3)
					{
						thermal_status = (volatile ULONG *)(cpu_lo - w[1] + w[2] + AVS_RO_TEMP_STATUS);
					}
				}
			}
		}
		
		DT_CloseKey(key);
	}
	
	DT_CloseKey(root);
	
	/* A sensor that says nothing valid now is left to the mailbox */
	
	if (thermal_status && !thermal_read(NULL))
	{
		thermal_status = NULL;
	}
	
	return (thermal_status != NULL);
}

/**********************************************************
 ** 
 ** thermal_read()
 ** 
 ** The temperature in thousandths of a degree, as the
 ** mailbox gives it. FALSE when there is no sensor to read
 ** here or when its value is not valid.
 ** 
 **********************************************************/

BOOL thermal_read(
	ULONG *a) // temperature
{
	ULONG status;
	LONG t;
	
	if (!thermal_status)
	{
		return (FALSE);
	}
	
	status = LE32(*thermal_status);
	
	if (!(status & AVS_TEMP_VALID))
	{
		return (FALSE);
	}
	
	t = thermal_slope * (LONG)(status & AVS_TEMP_DATA) + thermal_offset;
	
	if (a) *a = (t < 0) ? 0 : (ULONG)t;
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** END OF FILE
 ** 
 **********************************************************/
