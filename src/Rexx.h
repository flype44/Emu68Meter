#ifndef REXX_H
#define REXX_H

#include <libraries/mui.h>

#include "Gui.h"

/* The ARexx commands of the running program, on the port of the application (EMU68METER.1), besides the standard
   ones of MUI (QUIT, HIDE, SHOW...):

     STATUS      one line: what the program is and has done (key=value ...)
     MODE n      0 window with borders, 1 backdrop window, 2 borderless window
     RATE n      the refresh rate of the menu: 0 = 10 per second ... 5 = every 5 seconds
     RESET       forget the maxima
     ABOUT       open the About window
     SNAPSHOT    save the mode and the position (not in a dry run) */

struct MUI_Command * Rexx_Commands(struct Gui * gui);

#endif /* REXX_H */
