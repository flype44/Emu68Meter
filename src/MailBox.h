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
#define TAG_GET_TEMPERATURE      (0x00030006)
#define TAG_GET_TEMPERATURE_MAX  (0x0003000a)
#define TAG_GET_VOLTAGE          (0x00030003)
#define TAG_GET_VOLTAGE_MAX      (0x00030005)
#define TAG_GET_VOLTAGE_MIN      (0x00030008)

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
BOOL mbox_get_voltage(ULONG id, ULONG *a, ULONG *b, ULONG *c);

#endif /* _MAILBOX_H */
