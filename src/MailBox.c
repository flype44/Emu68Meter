/**********************************************************
 ** 
 ** MailBox Helper functions
 ** 
 ** The messages go through mailbox.resource when the
 ** machine has it: its lock keeps the users of the mailbox
 ** from taking each other's answers. Without it the
 ** VideoCore mailbox is driven here, directly. On the Pi 5
 ** family (BCM2712) the resource is never opened: the
 ** registers are found in the DeviceTree, and only what no
 ** other source gives is asked of the VideoCore (the PMIC).
 ** 
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <exec/types.h>
#include <exec/execbase.h>

#include <dos/dos.h>
#include <dos/dosextens.h>

#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/devicetree.h>
#include <proto/mailbox.h>

#include "Assembly.h"
#include "DeviceTree.h"
#include "MailBox.h"

/**********************************************************
 ** 
 ** DEFINES
 ** 
 **********************************************************/

/* status register flags */

#define MBOX_TX_FULL   (1UL << 31)
#define MBOX_RX_EMPTY  (1UL << 30)
#define MBOX_CHANMASK  (0xF)
#define MBOX_SIZE(x)   ((2+(x)+1)*4)
#define MBOX_REQUEST() ((ULONG*)(((ULONG)mbox_buffer + 127) & ~127))

/* The request buffer: the aligned 16 KB the messages are built in, and the room to align it */

#define MBOX_BUFFER_SIZE (4096*4 + 128)

#define MBOX_SEND() mbox_call(m, n)

/* A mailbox that does not answer must not hang the tool */

#define MBOX_TIMEOUT_SECS (3)
#define MBOX_POLLS        (4096)
#define DAY_TICKS         (1440UL * 60 * TICKS_PER_SECOND)

/**********************************************************
 ** 
 ** GLOBALS
 ** 
 **********************************************************/

APTR MailBox = NULL;

/* mailbox.resource, NULL when this machine does not have it: the mailbox is then driven here */

APTR MailboxBase = NULL;

/* Allocated, not static: the VideoCore reads and writes it by its address, which must be in
   Fast RAM (a static buffer can land in Chip RAM, which the VideoCore does not see at the
   same address). After a timeout the firmware may still write into it: it is then never freed */

STATIC UBYTE * mbox_buffer = NULL;

STATIC BOOL mbox_dead = FALSE;
STATIC BOOL mbox_absent = FALSE;

extern APTR DeviceTreeBase;

/**********************************************************
 ** 
 ** mbox_find()
 ** 
 ** Returns the m68k address of the mailbox registers, or
 ** NULL when it cannot be told.
 ** 
 ** 1. Emu68 may export the address already translated for
 **    the m68k in the "mbox-reg" property (address, size)
 **    of a node below /emu68. It is the only reliable
 **    source on the Pi 5 family, where "ranges" of the soc
 **    node still hold the 64 bit CPU address.
 ** 
 ** 2. Otherwise the "reg" of the node /aliases/mailbox
 **    points to is translated with the "ranges" of its
 **    parent, whatever it is called (/soc on a Pi 4,
 **    /soc@107c000000 on a CM5). A CPU address that does
 **    not fit into 32 bits is refused.
 ** 
 **********************************************************/

STATIC APTR mbox_find(VOID)
{
	APTR result = NULL;
	APTR key;
	
	/* The address Emu68 provides */
	
	if (key = DT_OpenKey("/emu68"))
	{
		APTR child = NULL;
		
		while (result == NULL && (child = DT_GetChild(key, child)))
		{
			APTR prop = DT_FindProperty(child, "mbox-reg");

			/* The Pi 5 family: /emu68/bcm2712-dwc2/mailbox, the m68k address of the registers */

			if (prop == NULL)
			{
				prop = DT_FindProperty(child, "mailbox");
			}

			if (prop && DT_GetPropLen(prop) >= sizeof(ULONG))
			{
				CONST ULONG * reg = DT_GetPropValue(prop);
				
				if (reg && reg[0])
				{
					result = (APTR)reg[0];
				}
			}
		}
		
		DT_CloseKey(key);
	}
	
	if (result)
	{
		return (result);
	}
	
	/* The VideoCore address of the mailbox, translated below */

	if (key = DT_OpenKey("/aliases"))
	{
		CONST_STRPTR mbox_alias = DT_GetPropValue(DT_FindProperty(key, "mailbox"));

		DT_CloseKey(key);

		if (mbox_alias && (key = DT_OpenKey(mbox_alias)))
		{
			APTR soc = DT_GetParent(key);
			APTR root = DT_OpenKey("/");
			APTR reg_prop = DT_FindProperty(key, "reg");
			APTR rng_prop = soc ? DT_FindProperty(soc, "ranges") : NULL;

			ULONG address_cells = 1;
			ULONG size_cells = 1;
			ULONG cpu_address_cells = 1;

			/* The cells that describe "reg" and "ranges" are those of the soc node */

			CONST ULONG * adr = soc ? GetPropValueRecursive(soc, "#address-cells") : NULL;
			CONST ULONG * siz = soc ? GetPropValueRecursive(soc, "#size-cells") : NULL;
			CONST ULONG * cpu = root ? DT_GetPropValue(DT_FindProperty(root, "#address-cells")) : NULL;

			CONST ULONG * reg = reg_prop ? DT_GetPropValue(reg_prop) : NULL;
			CONST ULONG * ranges = rng_prop ? DT_GetPropValue(rng_prop) : NULL;

			if (adr) address_cells = *adr;
			if (siz) size_cells = *siz;
			if (cpu) cpu_address_cells = *cpu;

			if (reg && address_cells > 0 && cpu_address_cells > 0 && size_cells > 0 &&
				DT_GetPropLen(reg_prop) >= address_cells * sizeof(ULONG))
			{
				ULONG address = reg[address_cells - 1];
				ULONG words = ranges ? DT_GetPropLen(rng_prop) / sizeof(ULONG) : 0;
				ULONG step = address_cells + cpu_address_cells + size_cells;
				ULONG i, j;

				if (rng_prop && words == 0)
				{
					/* An empty "ranges" maps the children to the same addresses */

					result = (APTR)address;
				}

				/* ranges is a list of <child-address parent-address size>: the VideoCore side
				   first, then the CPU side. Take the entry that holds the address */

				for (i = 0; result == NULL && i + step <= words; i += step)
				{
					ULONG phys_vc  = ranges[i + address_cells - 1];
					ULONG phys_cpu = ranges[i + address_cells + cpu_address_cells - 1];
					ULONG size     = ranges[i + step - 1];
					BOOL fits = TRUE;

					/* Any word above the lowest one of the CPU address is beyond 4 GB */

					for (j = 0; j < cpu_address_cells - 1; j++)
					{
						if (ranges[i + address_cells + j])
						{
							fits = FALSE;
						}
					}

					/* A size beyond 4 GB holds every address */

					for (j = 0; j < size_cells - 1; j++)
					{
						if (ranges[i + address_cells + cpu_address_cells + j])
						{
							size = 0xFFFFFFFF;
						}
					}

					if (fits && address >= phys_vc && address - phys_vc < size)
					{
						result = (APTR)(address - phys_vc + phys_cpu);
					}
				}
			}

			DT_CloseKey(root);
			DT_CloseKey(key);
		}
	}

	return (result);
}

/**********************************************************
 **
 ** mbox_init()
 **
 **********************************************************/

BOOL mbox_init(void)
{
	if (mbox_buffer == NULL && !mbox_dead && !mbox_absent && DeviceTreeBase)
	{
		APTR address = NULL;

		/* The resource knows where the mailbox is: it is looked for here only without it,
		   and always here on the Pi 5 family, which does not use the resource */

		if (IsBcm2712() || (MailboxBase = OpenResource("mailbox.resource")) == NULL)
		{
			MailboxBase = NULL;
			address = mbox_find();
		}

		if (MailboxBase == NULL && address == NULL)
		{
			fprintf(stderr, "The VideoCore mailbox is not described by the DeviceTree of this board.\n");
			mbox_absent = TRUE;
		}
		else if ((mbox_buffer = AllocMem(MBOX_BUFFER_SIZE, MEMF_FAST | MEMF_CLEAR)) == NULL)
		{
			fprintf(stderr, "No Fast RAM for the requests to the VideoCore mailbox.\n");
			mbox_absent = TRUE;
		}
		else
		{
			MailBox = address;
		}
	}

	return (mbox_buffer != NULL);
}

/**********************************************************
 **
 ** mbox_shared()
 **
 ** TRUE when the messages go through mailbox.resource
 **
 **********************************************************/

BOOL mbox_shared(void)
{
	return (MailboxBase != NULL);
}

/**********************************************************
 **
 ** mbox_exit()
 **
 ** Gives the request buffer back, unless the mailbox did not
 ** answer: the firmware may still write into it
 **
 **********************************************************/

void mbox_exit(void)
{
	if (mbox_buffer && !mbox_dead)
	{
		FreeMem(mbox_buffer, MBOX_BUFFER_SIZE);
		mbox_buffer = NULL;
		MailBox = NULL;
		MailboxBase = NULL;
	}
}

/**********************************************************
 ** 
 ** mbox_failed()
 ** 
 ** TRUE when the mailbox did not answer during this run
 ** 
 **********************************************************/

BOOL mbox_failed(void)
{
	return (mbox_dead);
}

/**********************************************************
 **
 ** mbox_not_found()
 **
 ** TRUE when the mailbox of this board could not be located
 **
 **********************************************************/

BOOL mbox_not_found(void)
{
	return (mbox_absent);
}

/**********************************************************
 ** 
 ** mbox_ticks()
 ** 
 ** Ticks (1/50 s) since midnight
 ** 
 **********************************************************/

STATIC ULONG mbox_ticks(VOID)
{
	struct DateStamp ds;
	
	DateStamp(&ds);
	
	return (ds.ds_Minute * (60UL * TICKS_PER_SECOND) + ds.ds_Tick);
}

/**********************************************************
 ** 
 ** mbox_expired()
 ** 
 **********************************************************/

STATIC BOOL mbox_expired(ULONG start)
{
	ULONG elapsed = (mbox_ticks() + DAY_TICKS - start) % DAY_TICKS;
	
	return (elapsed > MBOX_TIMEOUT_SECS * TICKS_PER_SECOND);
}

/**********************************************************
 ** 
 ** mbox_recv()
 **
 ** TRUE when the answer to the request sent as "expected"
 ** (its address and channel) came in time. A word that
 ** answers another request is not ours: it is dropped, not
 ** taken for our answer. It cannot be given back to its
 ** owner: only a lock shared with the other users of the
 ** mailbox would avoid that.
 **
 **********************************************************/

STATIC BOOL mbox_recv(ULONG expected, ULONG start)
{
	ULONG status, response;
	ULONG polls = 0;
	
	volatile ULONG *mbox_read   = (ULONG*)((ULONG)MailBox + 0x00);
	volatile ULONG *mbox_status = (ULONG*)((ULONG)MailBox + 0x18);
	
	do
	{
		do
		{
			status = LE32(*mbox_status);
			Nop();
			
			if (++polls % MBOX_POLLS == 0 && mbox_expired(start))
			{
				return (FALSE);
			}
		}
		while (status & MBOX_RX_EMPTY);
		
		Nop();
		response = LE32(*mbox_read);
		Nop();
	}
	while ((response ^ expected) & 0x3FFFFFFF);   /* not the bus alias bits 31-30 */
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** mbox_send()
 ** 
 ** TRUE when the request was written in time
 ** 
 **********************************************************/

STATIC BOOL mbox_send(ULONG channel, ULONG data, ULONG start)
{
	ULONG status;
	ULONG polls = 0;
	
	volatile ULONG *mbox_write  = (ULONG*)((ULONG)MailBox + 0x20);
	volatile ULONG *mbox_status = (ULONG*)((ULONG)MailBox + 0x38);   /* the write side has a status register of its own */
	
	data &= ~MBOX_CHANMASK;
	data |= channel & MBOX_CHANMASK;
	
	do
	{
		status = LE32(*mbox_status);
		Nop();
		
		if (++polls % MBOX_POLLS == 0 && mbox_expired(start))
		{
			return (FALSE);
		}
	}
	while (status & MBOX_TX_FULL);
	
	Nop();
	
	*mbox_write = LE32(data);
	
	return (TRUE);
}

/**********************************************************
 **
 ** mbox_answered()
 **
 ** TRUE when the firmware understood the first tag of the
 ** message m: the code of the message is 0x80000000
 ** (success) and bit 31 of the code of the tag is set. A
 ** tag the firmware does not support comes back with its
 ** buffer untouched, which would read as a value of 0.
 ** The other tags of a message are not checked: they keep
 ** the 0 the request left in their buffer.
 **
 **********************************************************/

#define MBOX_RESPONSE_OK  (0x80000000UL)

STATIC BOOL mbox_answered(ULONG * m)
{
	ULONG code = LE32(m[1]);
	ULONG tag  = LE32(m[2]);

	if (code != MBOX_RESPONSE_OK || !(LE32(m[4]) & MBOX_RESPONSE_OK))
	{
		fprintf(stderr, "The firmware did not answer the property $%08lx (reply $%08lx, $%08lx).\n",
			tag, code, LE32(m[4]));

		return (FALSE);
	}

	return (TRUE);
}

/**********************************************************
 **
 ** mbox_resource()
 **
 ** Sends the message m (n bytes) through mailbox.resource.
 ** MB_RawCommand() takes the words of the message in the
 ** byte order of the 68k, copies them to a buffer of its
 ** own (480 words at most) and sets the first word to
 ** $FFFFFFFF when the firmware did not answer. The message
 ** is built here as the firmware reads it: it is swapped
 ** for the call, and back for the callers.
 **
 **********************************************************/

STATIC BOOL mbox_resource(ULONG * m, ULONG n)
{
	ULONG i, words = n / 4;
	BOOL ok;

	for (i = 0; i < words; i++)
	{
		m[i] = LE32(m[i]);
	}

	MB_RawCommand(m);

	if (!(ok = (m[0] != 0xFFFFFFFF)))
	{
		m[0] = n;
	}

	for (i = 0; i < words; i++)
	{
		m[i] = LE32(m[i]);
	}

	return (ok);
}

/**********************************************************
 **
 ** mbox_call()
 ** 
 ** Sends the message m (n bytes) on channel 8 and waits
 ** for the answer. Once the mailbox failed to answer, it
 ** is not tried again in this run.
 ** 
 **********************************************************/

STATIC BOOL mbox_call(ULONG * m, ULONG n)
{
	BOOL ok = FALSE;
	ULONG start = mbox_ticks();
	
	if (mbox_buffer && !mbox_dead)
	{
		if (MailboxBase)
		{
			ok = mbox_resource(m, n);
		}
		else
		{
			CachePreDMA(m, &n, 0);
			
			ok = mbox_send(8, (ULONG)m, start) &&
				mbox_recv(((ULONG)m & ~MBOX_CHANMASK) | 8, start);
			
			CachePostDMA(m, &n, 0);
		}
		
		if (!ok && MailboxBase)
		{
			mbox_dead = TRUE;
			
			fputs("The VideoCore did not answer mailbox.resource.\n", stderr);
		}
		else if (!ok)
		{
			mbox_dead = TRUE;
			
			fprintf(stderr, "The VideoCore mailbox at $%08lx did not answer in %ld seconds.\n",
				(ULONG)MailBox, (LONG)MBOX_TIMEOUT_SECS);
		}
		else
		{
			ok = mbox_answered(m);
		}
	}
	
	return (ok);
}

/**********************************************************
 ** 
 ** mbox_get_board_revision()
 ** 
 **********************************************************/

BOOL mbox_get_board_revision(
	ULONG *a) // board revision code
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(4);               // m[] size
	ULONG  revision = 0;
	
	// Only the revision: the board model tag is obsolete, the Pi 5 firmware
	// does not support it and drops the tags that travel with it
	
	m[0] = LE32(n);                        // Message size in bytes
	m[1] = 0;                              // Process request
	m[2] = LE32(TAG_GET_BOARD_REVISION);   // Tag identifier
	m[3] = LE32(4);                        // Response size in bytes
	m[4] = 0;                              // Request
	m[5] = 0;                              // Response[0]: revision
	m[6] = 0;                              // End of message
	
	if (MBOX_SEND())                       // Send request
	{
		revision = LE32(m[5]);
	}
	
	// The revision code is also in the DeviceTree, as Linux reads it
	
	if (revision == 0)
	{
		revision = GetPropInt("/system", "linux,revision");
	}
	
	if (a) *a = revision;                  // board revision
	
	return (revision != 0);
}

/**********************************************************
 ** 
 ** mbox_get_clock_rate()
 ** 
 **********************************************************/

BOOL mbox_get_clock_rate(
	ULONG id, // clock id
	ULONG *a, // clock rate
	ULONG *b, // clock rate measured
	ULONG *c, // clock rate min
	ULONG *d) // clock rate max
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(4*5);             // m[] size
	
	m[ 0] = LE32(n);                       // Message size in bytes
	m[ 1] = 0;                             // Process request
	m[ 2] = LE32(TAG_GET_CLOCK_RATE);      // Tag identifier
	m[ 3] = LE32(8);                       // Response size in bytes
	m[ 4] = 0;                             // Request
	m[ 5] = LE32(id);                      // Response[0]
	m[ 6] = 0;                             // Response[1]
	m[ 7] = LE32(TAG_GET_CLOCK_RATE_M);    // Tag identifier
	m[ 8] = LE32(8);                       // Response size in bytes
	m[ 9] = 0;                             // Request
	m[10] = LE32(id);                      // Response[0]
	m[11] = 0;                             // Response[1]
	m[12] = LE32(TAG_GET_CLOCKRATE_MIN);   // Tag identifier
	m[13] = LE32(8);                       // Response size in bytes
	m[14] = 0;                             // Request
	m[15] = LE32(id);                      // Response[0]
	m[16] = 0;                             // Response[1]
	m[17] = LE32(TAG_GET_CLOCKRATE_MAX);   // Tag identifier
	m[18] = LE32(8);                       // Response size in bytes
	m[19] = 0;                             // Request
	m[20] = LE32(id);                      // Response[0]
	m[21] = 0;                             // Response[1]
	m[22] = 0;                             // End of message
	
	if (!MBOX_SEND())                      // Send request
	{
		return (FALSE);
	}
	
	if (a) *a = LE32(m[ 6]);               // clock rate
	if (b) *b = LE32(m[11]);               // clock rate measured
	if (c) *c = LE32(m[16]);               // clock rate min
	if (d) *d = LE32(m[21]);               // clock rate max
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** mbox_get_command_line()
 ** 
 **********************************************************/

BOOL mbox_get_command_line(
	STRPTR *a) // string
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(3+1024/4);        // m[] size: the 1024 bytes of the string are 256 words

	memset(m, 0, n);                       // The string, and the end tag after it (m[261])

	m[0] = LE32(n);                        // Message size in bytes
	m[1] = 0;                              // Process request
	m[2] = LE32(TAG_GET_COMMAND_LINE);     // Tag identifier
	m[3] = LE32(1024);                     // Response size in bytes
	m[4] = 0;                              // Request

	if (!MBOX_SEND())                      // Send request
	{
		return (FALSE);
	}

	((UBYTE *)&m[5])[1023] = 0;            // NULL-termination, inside the string buffer

	if (a) *a = (STRPTR)&m[5];             // string address
	
	return (TRUE);
}

/**********************************************************
 **
 ** pmic_value()
 **
 ** The value of a line such as "  EXT5V_V volt(24)=4.81328000V"
 ** of the reply, in millionths (micro-volts or micro-amps).
 ** The name starts the line, after spaces. 0 when NAME is not
 ** there.
 **
 **********************************************************/

STATIC ULONG pmic_value(CONST_STRPTR reply, CONST_STRPTR name)
{
	ULONG length = strlen(name);
	CONST_STRPTR p = reply;
	ULONG whole = 0, fraction = 0, scale = 100000;

	while (p && (p = strstr(p, name)))
	{
		if ((p == reply || p[-1] == ' ' || p[-1] == '\n') && p[length] == ' ')
		{
			p += length;

			while (*p && *p != '=' && *p != '\n')
			{
				p++;
			}

			if (*p != '=')
			{
				return (0);
			}

			p++;

			while (*p >= '0' && *p <= '9')
			{
				whole = whole * 10 + (*p++ - '0');
			}

			if (*p == '.')
			{
				p++;

				while (*p >= '0' && *p <= '9')
				{
					fraction += (*p++ - '0') * scale;
					scale /= 10;
				}
			}

			return (whole * 1000000 + fraction);
		}

		p += length;
	}

	return (0);
}

/**********************************************************
 **
 ** mbox_pmic_read_adc()
 **
 ** The "pmic_read_adc" command of the VideoCore firmware
 ** (property tag 0x00030080), as C:Pi5Diag sends it: the
 ** value buffer holds a result code (0 = success), then the
 ** command, and the answer replaces it with one line per
 ** channel: "  EXT5V_V volt(24)=4.81328000V", then the
 ** next channel.
 **
 **********************************************************/

#define GENCMD_BYTES  (1540)                   /* the value buffer: the result code and 1536 bytes of text */
#define GENCMD_NAME   "pmic_read_adc"

BOOL mbox_pmic_read_adc(
	struct PmicAdc *adc)
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(3+GENCMD_BYTES/4);// m[] size: 1564 bytes
	UBYTE *text = (UBYTE *)&m[6];          // The command, then its answer

	memset(m, 0, n);                       // The text, and the end tag after it

	m[0] = LE32(n);                        // Message size in bytes
	m[1] = 0;                              // Process request
	m[2] = LE32(TAG_GET_GENCMD_RESULT);    // Tag identifier
	m[3] = LE32(GENCMD_BYTES);             // Response size in bytes
	m[4] = 0;                              // Request
	m[5] = 0;                              // Response[0]: result code

	strcpy(text, GENCMD_NAME);

	if (!MBOX_SEND() || LE32(m[5]) != 0)   // Send request, and the firmware ran it
	{
		return (FALSE);
	}

	text[GENCMD_BYTES - 5] = 0;            // NULL-termination, inside the text buffer

	if (adc)
	{
		adc->Ext5vUv  = pmic_value(text, "EXT5V_V");
		adc->HdmiUv   = pmic_value(text, "HDMI_V");
		adc->Sys3v3Uv = pmic_value(text, "3V3_SYS_V");
		adc->CoreUv   = pmic_value(text, "VDD_CORE_V");
		adc->CoreUa   = pmic_value(text, "VDD_CORE_A");
	}

	return (adc == NULL || adc->Ext5vUv != 0 || adc->CoreUv != 0);
}

/**********************************************************
 ** 
 ** mbox_get_throttled()
 ** 
 ** The throttle flags of the firmware: bit 0 under-voltage,
 ** bit 1 ARM frequency capped, bit 2 throttled, bit 3 soft
 ** temperature limit; bits 16-19 are the same, since boot.
 ** 
 **********************************************************/

BOOL mbox_get_throttled(
	ULONG *a) // flags
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(3+1);             // m[] size
	
	m[0] = LE32(n);                        // Message size in bytes
	m[1] = 0;                              // Process request
	m[2] = LE32(TAG_GET_THROTTLED);        // Tag identifier
	m[3] = LE32(4);                        // Response size in bytes
	m[4] = 0;                              // Request
	m[5] = 0;                              // Response[0]: flags
	m[6] = 0;                              // End of message
	
	if (!MBOX_SEND())                      // Send request
	{
		return (FALSE);
	}
	
	if (a) *a = LE32(m[5]);                // flags
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** mbox_get_temperature()
 ** 
 **********************************************************/

BOOL mbox_get_temperature(
	ULONG id, // temperature id
	ULONG *a, // temperature
	ULONG *b) // temperature max
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(5+5);             // m[] size
	
	m[ 0] = LE32(n);                       // Message size in bytes
	m[ 1] = 0;                             // Process request
	m[ 2] = LE32(TAG_GET_TEMPERATURE);     // Tag identifier
	m[ 3] = LE32(8);                       // Response size in bytes
	m[ 4] = 0;                             // Request
	m[ 5] = LE32(id);                      // Response[0]: id
	m[ 6] = 0;                             // Response[1]: temp
	m[ 7] = LE32(TAG_GET_TEMPERATURE_MAX); // Tag identifier
	m[ 8] = LE32(8);                       // Response size in bytes
	m[ 9] = 0;                             // Request
	m[10] = LE32(id);                      // Response[0]: id
	m[11] = 0;                             // Response[1]: temp
	m[12] = 0;                             // End of message
	
	if (!MBOX_SEND())                      // Send request
	{
		return (FALSE);
	}
	
	if (a) *a = LE32(m[1+(1*5)]);          // temperature
	if (b) *b = LE32(m[1+(2*5)]);          // temperature max
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** mbox_get_voltage()
 ** 
 **********************************************************/

BOOL mbox_get_voltage(
	ULONG id, // voltage id
	ULONG *a, // voltage
	ULONG *b, // voltage min
	ULONG *c) // voltage max
{
	ULONG *m = MBOX_REQUEST();             // m[] addr
	ULONG  n = MBOX_SIZE(5+5+5);           // m[] size
	
	m[ 0] = LE32(n);                       // Message size in bytes
	m[ 1] = 0;                             // Process request
	m[ 2] = LE32(TAG_GET_VOLTAGE);         // Tag identifier
	m[ 3] = LE32(8);                       // Response size in bytes
	m[ 4] = 0;                             // Request
	m[ 5] = LE32(id);                      // Response[0]: id
	m[ 6] = 0;                             // Response[1]: voltage
	m[ 7] = LE32(TAG_GET_VOLTAGE_MIN);     // Tag identifier
	m[ 8] = LE32(8);                       // Response size in bytes
	m[ 9] = 0;                             // Request
	m[10] = LE32(id);                      // Response[0]: id
	m[11] = 0;                             // Response[1]: voltage
	m[12] = LE32(TAG_GET_VOLTAGE_MAX);     // Tag identifier
	m[13] = LE32(8);                       // Response size in bytes
	m[14] = 0;                             // Request
	m[15] = LE32(id);                      // Response[0]: id
	m[16] = 0;                             // Response[1]: voltage
	m[17] = 0;                             // End of message
	
	if (!MBOX_SEND())                      // Send request
	{
		return (FALSE);
	}
	
	if (a) *a = LE32(m[1+(1*5)]);          // voltage
	if (b) *b = LE32(m[1+(2*5)]);          // voltage min
	if (c) *c = LE32(m[1+(3*5)]);          // voltage max
	
	return (TRUE);
}

/**********************************************************
 ** 
 ** END OF FILE
 ** 
 **********************************************************/
