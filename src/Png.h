#ifndef PNG_H
#define PNG_H

#include <exec/types.h>

/* A decoded picture: Width x Height pixels of 0xAARRGGBB, in memory allocated by Png_Decode() */

struct PngImage
{
	ULONG   Width;
	ULONG   Height;
	ULONG * Argb;
};

/* Decodes a PNG file held in memory: 8 bits per channel, grey, RGB, palette or RGBA, not interlaced.
   FALSE (and nothing to free) for anything else, or a damaged file. */

BOOL Png_Decode(const UBYTE * data, ULONG size, struct PngImage * image);
VOID Png_Free(struct PngImage * image);

#endif /* PNG_H */
