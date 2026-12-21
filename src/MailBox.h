#ifndef _MAILBOX_H
#define _MAILBOX_H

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

/* VideoCore mailbox property tags (read only: this tool never writes) */

#define TAG_GET_BOARD_REVISION   (0x00010002)
#define TAG_GET_CLOCKRATE_MAX    (0x00030004)
#define TAG_GET_CLOCKRATE_MIN    (0x00030007)
#define TAG_GET_CLOCK_RATE       (0x00030002)
#define TAG_GET_CLOCK_RATE_M     (0x00030047)
#define TAG_GET_COMMAND_LINE     (0x00050001)
#define TAG_GET_THROTTLED        (0x00030046)
#define TAG_GET_TEMPERATURE      (0x00030006)
#define TAG_GET_TEMPERATURE_MAX  (0x0003000a)
#define TAG_GET_VOLTAGE          (0x00030003)
#define TAG_GET_VOLTAGE_MAX      (0x00030005)
#define TAG_GET_VOLTAGE_MIN      (0x00030008)
#define TAG_GET_GENCMD_RESULT    (0x00030080)   /* the firmware's "vcgencmd": a command line in, a text out */

/* The values of the "pmic_read_adc" command of the Pi 5 family (DA9091 PMIC), in micro-volts and micro-amps.
   A value the firmware did not report is 0 */

struct PmicAdc
{
	ULONG Ext5vUv;    /* EXT5V_V: the 5 V that reaches the board */
	ULONG HdmiUv;     /* HDMI_V */
	ULONG Sys3v3Uv;   /* 3V3_SYS_V */
	ULONG CoreUv;     /* VDD_CORE_V */
	ULONG CoreUa;     /* VDD_CORE_A */
};

/* voltage id of mbox_get_voltage() */

#define VOLTAGE_ID_CORE         (0x00000001)

/**********************************************************
 ** 
 ** Globals
 ** 
 **********************************************************/

/* m68k address of the mailbox registers, NULL until mbox_init() found it, and with mailbox.resource */

extern APTR MailBox;

/**********************************************************
 ** 
 ** Prototypes
 ** 
 **********************************************************/

BOOL mbox_init(void);
BOOL mbox_failed(void);
BOOL mbox_not_found(void);
BOOL mbox_shared(void);
void mbox_exit(void);

BOOL mbox_get_board_revision(ULONG *a);
BOOL mbox_get_clock_rate(ULONG id, ULONG *a, ULONG *b, ULONG *c, ULONG *d);
BOOL mbox_get_command_line(STRPTR *a);
BOOL mbox_get_temperature(ULONG id, ULONG *a, ULONG *b);
BOOL mbox_get_throttled(ULONG *a);
BOOL mbox_get_voltage(ULONG id, ULONG *a, ULONG *b, ULONG *c);
BOOL mbox_pmic_read_adc(struct PmicAdc *adc);

#endif /* _MAILBOX_H */
