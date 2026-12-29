#ifndef EMU68METER_H
#define EMU68METER_H

/*****************************************************************************
 * 
 * The name and the version of the program
 * 
 *****************************************************************************/

#define APP_NAME      "Emu68Meter"
#define APP_AUTHOR    "Philippe CARPENTIER"
#define APP_DATE      "29.12.2026"
#define APP_VERSION   "0.6"
#define APP_TITLE     APP_NAME " " APP_VERSION " by " APP_AUTHOR
#define APP_DESCR     "CPU Meter for PiStorm/Emu68."
#define APP_VERSTRING "$VER: " APP_NAME " " APP_VERSION " (" APP_DATE ") [GCC 6.5] " APP_AUTHOR

/* The tool types (or the arguments of a shell start) and their defaults */

#define DEFAULT_POPUP     (TRUE)  /* CX_POPUP=0 starts hidden, as an icon */
#define DEFAULT_PRIORITY  (1)     /* CX_PRIORITY: the priority of the commodity */
#define DEFAULT_DELAY     (5)     /* DELAY: the refresh, in 1/20 s: 5 = 250 ms */

#endif /* EMU68METER_H */
