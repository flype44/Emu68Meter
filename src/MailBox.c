/**********************************************************
 ** 
 ** MailBox Helper functions
 ** 
 ** The messages go through mailbox.resource, and through
 ** nothing else: its lock keeps the users of the mailbox
 ** from taking each other's answers, and it knows where the
 ** mailbox of the board is. Without the resource every
 ** getter returns FALSE and its caller keeps its default.
 ** 
 **********************************************************/

#include <stdio.h>
#include <string.h>

#include <exec/types.h>
#include <exec/execbase.h>

#include <proto/exec.h>
#include <proto/mailbox.h>

#include "Assembly.h"
#include "DeviceTree.h"
#include "MailBox.h"

/**********************************************************
 ** 
 ** DEFINES
 ** 
 **********************************************************/

#define MBOX_SIZE(x)   ((2+(x)+1)*4)
#define MBOX_REQUEST() ((ULONG*)(((ULONG)mbox_buffer + 127) & ~127))

/* The request buffer: the aligned 16 KB the messages are built in, and the room to align it.
   MB_RawCommand() copies a message to a buffer of its own: the firmware never sees this one */

#define MBOX_BUFFER_SIZE (4096*4 + 128)

#define MBOX_SEND() mbox_call(m, n)

/**********************************************************
 ** 
 ** GLOBALS
 ** 
 **********************************************************/

/* mailbox.resource, NULL when this Emu68 does not have it */

APTR MailboxBase = NULL;

STATIC UBYTE * mbox_buffer = NULL;

/* After a request the VideoCore did not answer, this many requests are not sent (some 10 s at the rate of
   the reader): it is left alone, then asked again */

#define MBOX_REST (50)

STATIC ULONG mbox_rest = 0;
STATIC BOOL mbox_dead = FALSE;   /* it happened once at least */
STATIC BOOL mbox_absent = FALSE;

/**********************************************************
 **
 ** mbox_init()
 **
 **********************************************************/

BOOL mbox_init(void)
{
	if (mbox_buffer == NULL && !mbox_absent)
	{
		if ((MailboxBase = OpenResource("mailbox.resource")) == NULL)
		{
			mbox_absent = TRUE;
		}
		else if ((mbox_buffer = AllocMem(MBOX_BUFFER_SIZE, MEMF_PUBLIC | MEMF_CLEAR)) == NULL)
		{
			MailboxBase = NULL;
			mbox_absent = TRUE;
		}
	}

	return (mbox_buffer != NULL);
}

/**********************************************************
 **
 ** mbox_exit()
 **
 **********************************************************/

void mbox_exit(void)
{
	if (mbox_buffer)
	{
		FreeMem(mbox_buffer, MBOX_BUFFER_SIZE);
		mbox_buffer = NULL;
		MailboxBase = NULL;
	}
}

/**********************************************************
 ** 
 ** mbox_failed()
 ** 
 ** TRUE when the mailbox did not answer, once at least,
 ** during this run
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
 ** TRUE when this Emu68 has no mailbox.resource
 **
 **********************************************************/

BOOL mbox_not_found(void)
{
	return (mbox_absent);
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

	return (code == MBOX_RESPONSE_OK && (LE32(m[4]) & MBOX_RESPONSE_OK) != 0);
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
 ** Sends the message m (n bytes) and waits for the answer.
 ** After a request the VideoCore did not answer, the next
 ** MBOX_REST ones are not sent, then it is asked again.
 **
 **********************************************************/

STATIC BOOL mbox_call(ULONG * m, ULONG n)
{
	BOOL ok = FALSE;

	if (mbox_rest)
	{
		mbox_rest--;
	}
	else if (mbox_buffer)
	{
		if (!(ok = mbox_resource(m, n)))
		{
			/* The log says it at the end of the program (mbox_failed()) */

			mbox_dead = TRUE;
			mbox_rest = MBOX_REST;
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
