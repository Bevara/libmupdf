/*
 *  jxrlib-facing half of the JPEG XR decoder - see jxr_decode.h for why it is a
 *  translation unit of its own.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */

/* jxrlib's headers only compile with __ANSI__ defined: without it, and off
 * Windows, guiddef.h expands FAR to the 16-bit "_far" keyword and every
 * DEFINE_GUID declaration becomes a syntax error. The library itself is built
 * with the same define. */
#define __ANSI__ 1
#define DISABLE_PERF_MEASUREMENT 1

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include <JXRGlue.h>

#include "jxr_decode.h"

/* (a size that a 32-bit address space could not hold anyway) */
#define JXR_MAX_PIXELS (256u * 1024 * 1024)

typedef struct
{
	PKFactory *factory;
	struct WMPStream *stream;
	PKImageDecode *decoder;
	PKPixelInfo info;
} Reader;

static void reader_close(Reader *r)
{
	if (r->decoder)
		r->decoder->Release(&r->decoder);
	else if (r->stream)
		r->stream->Close(&r->stream);
	if (r->factory)
		r->factory->Release(&r->factory);
}

static int reader_open(Reader *r, const unsigned char *data, size_t size, JXRPicture *out)
{
	I32 w = 0, h = 0;
	U32 icc_size = 0;

	memset(r, 0, sizeof(*r));
	if (PKCreateFactory(&r->factory, PK_SDK_VERSION) != WMP_errSuccess)
		return JXR_DEC_ERR_MEMORY;
	/* the stream only borrows the caller's bytes; nothing here outlives the call */
	if (r->factory->CreateStreamFromMemory(&r->stream, (void *)data, size) != WMP_errSuccess || PKImageDecode_Create_WMP(&r->decoder) != WMP_errSuccess)
		return JXR_DEC_ERR_MEMORY;
	if (r->decoder->Initialize(r->decoder, r->stream) != WMP_errSuccess)
		return JXR_DEC_ERR_BITSTREAM;
	if (r->decoder->GetSize(r->decoder, &w, &h) != WMP_errSuccess || w <= 0 || h <= 0 || (unsigned)w > JXR_MAX_PIXELS / (unsigned)h)
		return JXR_DEC_ERR_BITSTREAM;
	r->info.pGUIDPixFmt = &r->decoder->guidPixFormat;
	if (PixelFormatLookup(&r->info, LOOKUP_FORWARD) != WMP_errSuccess)
		return JXR_DEC_ERR_PIXFMT;

	out->width = (unsigned int)w;
	out->height = (unsigned int)h;
	if (r->decoder->GetResolution(r->decoder, &out->xres, &out->yres) != WMP_errSuccess || !(out->xres >= 1 && out->yres >= 1 && out->xres < 100000 && out->yres < 100000))
		out->xres = out->yres = 96;
	out->alpha = !!(r->info.grBit & PK_pixfmtHasAlpha);
	out->premultiplied = !!(r->info.grBit & PK_pixfmtPreMul);
	switch (r->info.cfColorFormat)
	{
	case Y_ONLY:
		out->colours = 1;
		break;
	case CMYK:
		out->colours = 4;
		break;
	case NCOMPONENT:
		/* three are RGB and four are CMYK, or close to it, with a profile of their own */
		out->colours = (int)r->info.cChannel - out->alpha;
		if (out->colours != 3 && out->colours != 4)
			return JXR_DEC_ERR_PIXFMT;
		break;
	default:
		out->colours = 3;
	}

	if (r->decoder->GetColorContext(r->decoder, NULL, &icc_size) == WMP_errSuccess && icc_size > 128 && icc_size < size)
	{
		out->icc = (unsigned char *)malloc(icc_size);
		if (!out->icc)
			return JXR_DEC_ERR_MEMORY;
		if (r->decoder->GetColorContext(r->decoder, out->icc, &icc_size) == WMP_errSuccess)
			out->icc_size = icc_size;
		else
		{
			free(out->icc);
			out->icc = NULL;
		}
	}
	return JXR_DEC_OK;
}

void jxr_free(JXRPicture *picture)
{
	free(picture->icc);
	free(picture->samples);
	picture->icc = picture->samples = NULL;
}

/* Integers of 8 and 16 bits are read as they are, whatever their number. The
 * other formats (fixed and floating point, packed RGB, black and white) go
 * through jxrlib's converter, which has one target for each of them. */
static int reader_decode(Reader *r, JXRPicture *out)
{
	static const PKPixelFormatGUID *const targets[] = {&GUID_PKPixelFormat24bppRGB, &GUID_PKPixelFormat32bppRGBA, &GUID_PKPixelFormat8bppGray};
	static const int target_size[] = {3, 4, 1};
	const BITDEPTH_BITS depth = r->info.bdBitDepth;
	const int plain = (depth == BD_8 || depth == BD_16) && !IsEqualGUID(r->info.pGUIDPixFmt, &GUID_PKPixelFormat32bppRGBE);
	const int samples = out->colours + out->alpha;
	const int bgr = plain && (r->info.grBit & PK_pixfmtBGR);
	PKFormatConverter *converter = NULL;
	unsigned char *scratch = NULL;
	size_t pixel, stride, x, y;
	PKRect rect;
	int ret = JXR_DEC_ERR_DECODE, i, step;
	ERR err;

	/* what JxrDecApp fills in before it touches the image: left at zero, the
	 * frame would be cropped to nothing */
	r->decoder->WMP.wmiSCP.uAlphaMode = out->alpha ? 2 : 0;
	r->decoder->WMP.wmiSCP.bVerbose = FALSE;
	r->decoder->WMP.bIgnoreOverlap = FALSE;
	r->decoder->WMP.wmiI.cfColorFormat = r->info.cfColorFormat;
	r->decoder->WMP.wmiI.bdBitDepth = depth;
	r->decoder->WMP.wmiI.cBitsPerUnit = r->info.cbitUnit;
	r->decoder->WMP.wmiI.cThumbnailWidth = r->decoder->WMP.wmiI.cWidth;
	r->decoder->WMP.wmiI.cThumbnailHeight = r->decoder->WMP.wmiI.cHeight;
	r->decoder->WMP.wmiI.bSkipFlexbits = FALSE;
	r->decoder->WMP.wmiI.cROILeftX = 0;
	r->decoder->WMP.wmiI.cROITopY = 0;
	r->decoder->WMP.wmiI.cROIWidth = out->width;
	r->decoder->WMP.wmiI.cROIHeight = out->height;
	r->decoder->WMP.wmiI.oOrientation = O_NONE;
	r->decoder->WMP.wmiI.cPostProcStrength = 0;

	/* the converter works in place: room for the wider of the two formats */
	pixel = (r->info.cbitUnit + 7) / 8;
	if (pixel < 4)
		pixel = 4;
	stride = (size_t)out->width * pixel;
	/* (and for the whole macroblocks that the decoder writes) */
	scratch = (unsigned char *)calloc((size_t)out->height + 16, stride + 16 * pixel);
	out->samples = (unsigned char *)malloc((size_t)out->width * out->height * samples);
	if (!scratch || !out->samples)
	{
		ret = JXR_DEC_ERR_MEMORY;
		goto done;
	}

	rect.X = rect.Y = 0;
	rect.Width = (I32)out->width;
	rect.Height = (I32)out->height;
	if (plain)
	{
		pixel = r->info.cbitUnit / 8;
		step = depth == BD_16 ? 2 : 1;
		err = r->decoder->Copy(r->decoder, &rect, scratch, (U32)stride);
	}
	else
	{
		for (i = 0; i < 3; i++)
		{
			if (PKCodecFactory_CreateFormatConverter(&converter) != WMP_errSuccess)
			{
				ret = JXR_DEC_ERR_MEMORY;
				goto done;
			}
			if (converter->Initialize(converter, r->decoder, NULL, *targets[i]) == WMP_errSuccess)
				break;
			converter->Release(&converter);
			converter = NULL;
		}
		if (i == 3 || target_size[i] != samples)
		{
			ret = JXR_DEC_ERR_PIXFMT;
			goto done;
		}
		pixel = (size_t)target_size[i];
		step = 1;
		err = converter->Copy(converter, &rect, scratch, (U32)stride);
	}
	if (err != WMP_errSuccess)
		goto done;

	for (y = 0; y < out->height; y++)
	{
		const unsigned char *from = scratch + y * stride;
		unsigned char *to = out->samples + y * out->width * samples;
		for (x = 0; x < out->width; x++, from += pixel, to += samples)
		{
			if (step == 1)
				memcpy(to, from, (size_t)samples);
			else
				for (i = 0; i < samples; i++)
					to[i] = (unsigned char)(((from[2 * i] | from[2 * i + 1] << 8) * 255u + 32767) / 65535);
			if (bgr)
			{
				const unsigned char blue = to[0];
				to[0] = to[2];
				to[2] = blue;
			}
		}
	}
	ret = JXR_DEC_OK;

done:
	free(scratch);
	if (converter)
		converter->Release(&converter);
	return ret;
}

/* (what jxrlib allocated before it failed an assertion is lost: it has no
 * owner that could be asked) */
static jmp_buf assertion;
static int reading;

void jxr_assertion_failed(void)
{
	if (reading)
		longjmp(assertion, 1);
}

static int read_picture(const unsigned char *data, size_t size, JXRPicture *out, int pixels)
{
	int ret;

	memset(out, 0, sizeof(*out));
	if (setjmp(assertion))
		ret = JXR_DEC_ERR_BITSTREAM;
	else
	{
		Reader r;
		reading = 1;
		ret = reader_open(&r, data, size, out);
		if (ret == JXR_DEC_OK && pixels)
			ret = reader_decode(&r, out);
		reader_close(&r);
	}
	reading = 0;
	if (ret != JXR_DEC_OK)
		jxr_free(out);
	return ret;
}

int jxr_read_header(const unsigned char *data, size_t size, JXRPicture *out)
{
	return read_picture(data, size, out, 0);
}

int jxr_read(const unsigned char *data, size_t size, JXRPicture *out)
{
	return read_picture(data, size, out, 1);
}
