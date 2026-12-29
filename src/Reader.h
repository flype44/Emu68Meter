#ifndef READER_H
#define READER_H

#include <exec/types.h>

#include "Stats.h"

/* The process that asks the VideoCore, apart from the one that draws (see Reader.c) */

BOOL Reader_Start(struct Stats * stats);
VOID Reader_Stop(VOID);

#endif /* READER_H */
