/**********************************************************
 **
 ** A small PNG decoder
 **
 ** The skin is compiled into the program as a PNG file, and
 ** a skin read from a file is the same format: no datatype
 ** and no library is needed to show it.
 **
 ** The inflate part follows the structure of puff.c by
 ** Mark Adler (zlib, public domain): canonical Huffman
 ** codes decoded bit by bit, small and easy to check.
 **
 **********************************************************/

#include <exec/types.h>
#include <exec/memory.h>

#include <proto/exec.h>

#include "Png.h"

/**********************************************************
 **
 ** Inflate
 **
 **********************************************************/

#define MAXBITS   (15)
#define MAXLCODES (286)
#define MAXDCODES (30)
#define FIXLCODES (288)

struct Huffman
{
	WORD count[MAXBITS + 1];  /* the number of codes of each length  */
	WORD symbol[FIXLCODES];   /* the symbols, by length then by value */
};

struct Inflater
{
	const UBYTE * in;
	ULONG         inLen;
	ULONG         inPos;
	ULONG         bitBuf;
	LONG          bitCnt;
	UBYTE       * out;
	ULONG         outLen;
	ULONG         outPos;

	struct Huffman lenCode;
	struct Huffman distCode;
	WORD           lengths[MAXLCODES + MAXDCODES];
};

STATIC const WORD LenBase[29] = {
	3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
	35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };

STATIC const WORD LenExtra[29] = {
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };

STATIC const WORD DistBase[30] = {
	1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
	257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
	8193, 12289, 16385, 24577 };

STATIC const WORD DistExtra[30] = {
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
	7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

/* Takes 'need' bits from the stream, the least significant first: -1 when it ends */

STATIC LONG Bits(struct Inflater * s, LONG need)
{
	ULONG val = s->bitBuf;

	while (s->bitCnt < need)
	{
		if (s->inPos >= s->inLen)
		{
			return (-1);
		}

		val |= (ULONG)s->in[s->inPos++] << s->bitCnt;
		s->bitCnt += 8;
	}

	s->bitBuf  = val >> need;
	s->bitCnt -= need;

	return ((LONG)(val & ((1UL << need) - 1)));
}

/* One symbol of a canonical Huffman code: a negative value for a damaged stream */

STATIC LONG Decode(struct Inflater * s, const struct Huffman * h)
{
	LONG code = 0, first = 0, index = 0, len, bit, count;

	for (len = 1; len <= MAXBITS; len++)
	{
		if ((bit = Bits(s, 1)) < 0)
		{
			return (-1);
		}

		code  |= bit;
		count  = h->count[len];

		if (code - count < first)
		{
			return (h->symbol[index + (code - first)]);
		}

		index += count;
		first += count;
		first <<= 1;
		code  <<= 1;
	}

	return (-2);
}

/* Builds the decoding tables from the code lengths: 0 when complete, > 0 when some codes are unused, < 0 when over-subscribed */

STATIC LONG Construct(struct Huffman * h, const WORD * length, LONG n)
{
	WORD offs[MAXBITS + 1];
	LONG symbol, len, left;

	for (len = 0; len <= MAXBITS; len++)
	{
		h->count[len] = 0;
	}

	for (symbol = 0; symbol < n; symbol++)
	{
		h->count[length[symbol]]++;
	}

	if (h->count[0] == n)
	{
		return (0);
	}

	left = 1;

	for (len = 1; len <= MAXBITS; len++)
	{
		left <<= 1;
		left -= h->count[len];

		if (left < 0)
		{
			return (left);
		}
	}

	offs[1] = 0;

	for (len = 1; len < MAXBITS; len++)
	{
		offs[len + 1] = offs[len] + h->count[len];
	}

	for (symbol = 0; symbol < n; symbol++)
	{
		if (length[symbol] != 0)
		{
			h->symbol[offs[length[symbol]]++] = symbol;
		}
	}

	return (left);
}

/* The data of a block, with the given codes: 0 when it is right */

STATIC LONG Codes(struct Inflater * s)
{
	LONG symbol, len, dist;

	for (;;)
	{
		if ((symbol = Decode(s, &s->lenCode)) < 0)
		{
			return (symbol);
		}

		if (symbol < 256)
		{
			if (s->outPos >= s->outLen)
			{
				return (-3);
			}

			s->out[s->outPos++] = symbol;
		}
		else if (symbol == 256)
		{
			return (0);
		}
		else
		{
			symbol -= 257;

			if (symbol >= 29)
			{
				return (-4);
			}

			len = Bits(s, LenExtra[symbol]);

			if (len < 0)
			{
				return (-1);
			}

			len += LenBase[symbol];

			if ((symbol = Decode(s, &s->distCode)) < 0)
			{
				return (symbol);
			}

			if (symbol >= 30)
			{
				return (-5);
			}

			dist = Bits(s, DistExtra[symbol]);

			if (dist < 0)
			{
				return (-1);
			}

			dist += DistBase[symbol];

			if ((ULONG)dist > s->outPos || s->outPos + len > s->outLen)
			{
				return (-6);
			}

			while (len--)
			{
				s->out[s->outPos] = s->out[s->outPos - dist];
				s->outPos++;
			}
		}
	}
}

STATIC LONG Stored(struct Inflater * s)
{
	ULONG len, nlen;

	s->bitBuf = 0;
	s->bitCnt = 0;

	if (s->inPos + 4 > s->inLen)
	{
		return (-1);
	}

	len  = s->in[s->inPos]     | (s->in[s->inPos + 1] << 8);
	nlen = s->in[s->inPos + 2] | (s->in[s->inPos + 3] << 8);

	s->inPos += 4;

	if (len != (~nlen & 0xFFFF) || s->inPos + len > s->inLen || s->outPos + len > s->outLen)
	{
		return (-7);
	}

	while (len--)
	{
		s->out[s->outPos++] = s->in[s->inPos++];
	}

	return (0);
}

STATIC LONG Fixed(struct Inflater * s)
{
	LONG symbol;

	for (symbol =   0; symbol < 144; symbol++) s->lengths[symbol] = 8;
	for (          ; symbol < 256; symbol++) s->lengths[symbol] = 9;
	for (          ; symbol < 280; symbol++) s->lengths[symbol] = 7;
	for (          ; symbol < FIXLCODES; symbol++) s->lengths[symbol] = 8;

	Construct(&s->lenCode, s->lengths, FIXLCODES);

	for (symbol = 0; symbol < MAXDCODES; symbol++) s->lengths[symbol] = 5;

	Construct(&s->distCode, s->lengths, MAXDCODES);

	return (Codes(s));
}

STATIC LONG Dynamic(struct Inflater * s)
{
	STATIC const UBYTE order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

	LONG nlen, ndist, ncode, index, err, symbol, len, rep;

	nlen  = Bits(s, 5);
	ndist = Bits(s, 5);
	ncode = Bits(s, 4);

	if (nlen < 0 || ndist < 0 || ncode < 0)
	{
		return (-1);
	}

	nlen += 257;
	ndist += 1;
	ncode += 4;

	if (nlen > MAXLCODES || ndist > MAXDCODES)
	{
		return (-8);
	}

	for (index = 0; index < ncode; index++)
	{
		if ((len = Bits(s, 3)) < 0)
		{
			return (-1);
		}

		s->lengths[order[index]] = len;
	}

	for (; index < 19; index++)
	{
		s->lengths[order[index]] = 0;
	}

	/* The codes of the lengths: complete, or the stream is damaged */

	if (Construct(&s->lenCode, s->lengths, 19) != 0)
	{
		return (-9);
	}

	index = 0;

	while (index < nlen + ndist)
	{
		if ((symbol = Decode(s, &s->lenCode)) < 0)
		{
			return (symbol);
		}

		if (symbol < 16)
		{
			s->lengths[index++] = symbol;
		}
		else
		{
			len = 0;

			if (symbol == 16)
			{
				if (index == 0)
				{
					return (-10);
				}

				len = s->lengths[index - 1];
				rep = Bits(s, 2);
				rep += 3;
			}
			else if (symbol == 17)
			{
				rep = Bits(s, 3);
				rep += 3;
			}
			else
			{
				rep = Bits(s, 7);
				rep += 11;
			}

			if (rep < 3 || index + rep > nlen + ndist)
			{
				return (-11);
			}

			while (rep--)
			{
				s->lengths[index++] = len;
			}
		}
	}

	if (s->lengths[256] == 0)
	{
		return (-12);
	}

	/* The code of the literals and lengths may be incomplete if it has only one code */

	err = Construct(&s->lenCode, s->lengths, nlen);

	if (err < 0 || (err > 0 && nlen - s->lenCode.count[0] != 1))
	{
		return (-13);
	}

	err = Construct(&s->distCode, s->lengths + nlen, ndist);

	if (err < 0 || (err > 0 && ndist - s->distCode.count[0] != 1))
	{
		return (-14);
	}

	return (Codes(s));
}

/* A zlib stream (2 bytes of header, the blocks, the checksum that is not checked) into 'out': TRUE when it filled it right */

STATIC BOOL Inflate(const UBYTE * in, ULONG inLen, UBYTE * out, ULONG outLen)
{
	struct Inflater * s;
	LONG last, type, err = 0;

	if (inLen < 2 || (in[0] & 0x0F) != 8 || ((in[0] << 8) | in[1]) % 31 != 0 || (in[1] & 0x20))
	{
		return (FALSE);
	}

	if (!(s = (struct Inflater *)AllocVec(sizeof(struct Inflater), MEMF_ANY | MEMF_CLEAR)))
	{
		return (FALSE);
	}

	s->in     = in;
	s->inLen  = inLen;
	s->inPos  = 2;
	s->out    = out;
	s->outLen = outLen;

	do
	{
		last = Bits(s, 1);
		type = Bits(s, 2);

		if (last < 0 || type < 0)
		{
			err = -1;
		}
		else if (type == 0)
		{
			err = Stored(s);
		}
		else if (type == 1)
		{
			err = Fixed(s);
		}
		else if (type == 2)
		{
			err = Dynamic(s);
		}
		else
		{
			err = -15;
		}
	}
	while (!last && !err);

	err = err ? err : (s->outPos == s->outLen ? 0 : -16);

	FreeVec(s);

	return (err == 0);
}

/**********************************************************
 **
 ** PNG
 **
 **********************************************************/

STATIC ULONG Read32(const UBYTE * p)
{
	return (((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3]);
}

STATIC LONG Paeth(LONG a, LONG b, LONG c)
{
	LONG p  = a + b - c;
	LONG pa = p > a ? p - a : a - p;
	LONG pb = p > b ? p - b : b - p;
	LONG pc = p > c ? p - c : c - p;

	if (pa <= pb && pa <= pc)
		return (a);

	return (pb <= pc ? b : c);
}

/* Undoes the filters of the scanlines, in place: 'bpp' is the number of bytes of a pixel, 'row' the bytes of a line */

STATIC BOOL Unfilter(UBYTE * raw, ULONG height, ULONG row, ULONG bpp)
{
	ULONG y, i;

	for (y = 0; y < height; y++)
	{
		UBYTE * line  = raw + y * (row + 1) + 1;
		UBYTE * above = y ? line - (row + 1) : NULL;
		UBYTE   type  = line[-1];

		for (i = 0; i < row; i++)
		{
			LONG a = (i >= bpp) ? line[i - bpp] : 0;
			LONG b = above ? above[i] : 0;
			LONG c = (above && i >= bpp) ? above[i - bpp] : 0;

			switch (type)
			{
			case 0:                                                   break;
			case 1: line[i] = (UBYTE)(line[i] + a);                   break;
			case 2: line[i] = (UBYTE)(line[i] + b);                   break;
			case 3: line[i] = (UBYTE)(line[i] + ((a + b) >> 1));      break;
			case 4: line[i] = (UBYTE)(line[i] + Paeth(a, b, c));      break;
			default: return (FALSE);
			}
		}
	}

	return (TRUE);
}

BOOL Png_Decode(const UBYTE * data, ULONG size, struct PngImage * image)
{
	STATIC const UBYTE signature[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

	ULONG   pos = 8, width = 0, height = 0, idatLen = 0, row, bpp, x, y, rawSize, n;
	UBYTE   bitDepth = 0, colorType = 0, interlace = 0, haveHeader = 0;
	UBYTE   palette[256][4];
	UBYTE * idat = NULL, * raw = NULL;
	ULONG * argb = NULL;
	BOOL    ok = FALSE;

	image->Width  = 0;
	image->Height = 0;
	image->Argb   = NULL;

	if (size < 8)
	{
		return (FALSE);
	}

	for (n = 0; n < 8; n++)
	{
		if (data[n] != signature[n])
		{
			return (FALSE);
		}
	}

	for (n = 0; n < 256; n++)
	{
		palette[n][0] = palette[n][1] = palette[n][2] = 0;
		palette[n][3] = 255;
	}

	/* The chunks: the header, the palette, its transparency, and the data in pieces */

	while (pos + 12 <= size)
	{
		ULONG         len  = Read32(data + pos);
		const UBYTE * type = data + pos + 4;
		const UBYTE * body = data + pos + 8;

		if (len > size - pos - 12)
		{
			return (FALSE);
		}

		if (type[0] == 'I' && type[1] == 'H' && type[2] == 'D' && type[3] == 'R' && len >= 13)
		{
			width     = Read32(body);
			height    = Read32(body + 4);
			bitDepth  = body[8];
			colorType = body[9];
			interlace = body[12];
			haveHeader = 1;
		}
		else if (type[0] == 'P' && type[1] == 'L' && type[2] == 'T' && type[3] == 'E')
		{
			for (n = 0; n < len / 3 && n < 256; n++)
			{
				palette[n][0] = body[n * 3];
				palette[n][1] = body[n * 3 + 1];
				palette[n][2] = body[n * 3 + 2];
			}
		}
		else if (type[0] == 't' && type[1] == 'R' && type[2] == 'N' && type[3] == 'S' && colorType == 3)
		{
			for (n = 0; n < len && n < 256; n++)
			{
				palette[n][3] = body[n];
			}
		}
		else if (type[0] == 'I' && type[1] == 'D' && type[2] == 'A' && type[3] == 'T')
		{
			UBYTE * grown = (UBYTE *)AllocVec(idatLen + len + 1, MEMF_ANY);

			if (!grown)
			{
				goto done;
			}

			for (n = 0; n < idatLen; n++)
			{
				grown[n] = idat[n];
			}

			for (n = 0; n < len; n++)
			{
				grown[idatLen + n] = body[n];
			}

			if (idat)
			{
				FreeVec(idat);
			}

			idat     = grown;
			idatLen += len;
		}
		else if (type[0] == 'I' && type[1] == 'E' && type[2] == 'N' && type[3] == 'D')
		{
			break;
		}

		pos += 12 + len;
	}

	/* What is read: 8 bits per channel, not interlaced, of a size that fits in memory */

	if (!haveHeader || !idat || bitDepth != 8 || interlace != 0 || width == 0 || height == 0 ||
		width > 4096 || height > 4096)
	{
		goto done;
	}

	switch (colorType)
	{
	case 0:  bpp = 1; break;
	case 2:  bpp = 3; break;
	case 3:  bpp = 1; break;
	case 6:  bpp = 4; break;
	default: goto done;
	}

	row     = width * bpp;
	rawSize = height * (row + 1);

	if (!(raw = (UBYTE *)AllocVec(rawSize, MEMF_ANY)))
	{
		goto done;
	}

	if (!Inflate(idat, idatLen, raw, rawSize) || !Unfilter(raw, height, row, bpp))
	{
		goto done;
	}

	if (!(argb = (ULONG *)AllocVec(width * height * sizeof(ULONG), MEMF_ANY)))
	{
		goto done;
	}

	for (y = 0; y < height; y++)
	{
		const UBYTE * line = raw + y * (row + 1) + 1;
		ULONG       * dst  = argb + y * width;

		for (x = 0; x < width; x++)
		{
			const UBYTE * p = line + x * bpp;

			switch (colorType)
			{
			case 0:  dst[x] = 0xFF000000UL | ((ULONG)p[0] << 16) | ((ULONG)p[0] << 8) | p[0]; break;
			case 2:  dst[x] = 0xFF000000UL | ((ULONG)p[0] << 16) | ((ULONG)p[1] << 8) | p[2]; break;
			case 3:  dst[x] = ((ULONG)palette[p[0]][3] << 24) | ((ULONG)palette[p[0]][0] << 16) |
			                  ((ULONG)palette[p[0]][1] << 8)  | palette[p[0]][2];             break;
			default: dst[x] = ((ULONG)p[3] << 24) | ((ULONG)p[0] << 16) | ((ULONG)p[1] << 8) | p[2]; break;
			}
		}
	}

	image->Width  = width;
	image->Height = height;
	image->Argb   = argb;
	argb = NULL;
	ok   = TRUE;

done:
	if (argb) FreeVec(argb);
	if (raw)  FreeVec(raw);
	if (idat) FreeVec(idat);

	return (ok);
}

VOID Png_Free(struct PngImage * image)
{
	if (image->Argb)
	{
		FreeVec(image->Argb);
		image->Argb = NULL;
	}

	image->Width  = 0;
	image->Height = 0;
}
