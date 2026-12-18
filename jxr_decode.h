/*
 *  Minimal C surface over jxrlib, deliberately free of both jxrlib and GPAC
 *  types: each has a Bool of its own, and they are not the same. Everything
 *  that touches jxrlib lives in jxr_decode.c.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */

#ifndef _JXR_DECODE_H_
#define _JXR_DECODE_H_

#include <stddef.h>

typedef struct
{
	unsigned int width, height;
	float xres, yres;  /* dots per inch */
	int colours;       /* 1 grey, 3 RGB, 4 CMYK */
	int alpha;         /* 1 when an opacity follows the colours of each pixel */
	int premultiplied; /* the colours are multiplied by it already */
	unsigned char *icc; /* the colour profile of the file, or NULL */
	size_t icc_size;
	unsigned char *samples; /* 8 bits each, rows without padding; NULL after jxr_read_header */
} JXRPicture;

/* Both return 0 or one of the codes below, and release what they allocated
 * when they fail. jxr_free releases a picture that they filled in. */
int jxr_read_header(const unsigned char *data, size_t size, JXRPicture *out);
int jxr_read(const unsigned char *data, size_t size, JXRPicture *out);
void jxr_free(JXRPicture *picture);

/* To be called by the C library's assertion handler: jxrlib asserts on some
 * damaged files, and the picture alone should be given up, not the document.
 * Returns when no picture is being read. */
void jxr_assertion_failed(void);

#define JXR_DEC_OK              0
#define JXR_DEC_ERR_MEMORY     -1
#define JXR_DEC_ERR_BITSTREAM  -2   /* not a JPEG XR file, or a broken one */
#define JXR_DEC_ERR_PIXFMT     -3   /* five colours or more: no meaning without their profile */
#define JXR_DEC_ERR_DECODE     -4   /* the image data itself failed to decode */

#endif
