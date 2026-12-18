/*
 *  JPEG XR pictures (Windows Media Photo), which XPS documents may contain.
 *  MuPDF leaves them blank without a codec of its licensor's; these two
 *  functions take the place of its own ones and call jxrlib instead.
 *
 *  This file is part of the Bevara filters, AGPL-3.0-or-later as MuPDF is.
 */
#include <string.h>

#include <mupdf/fitz.h>

#include "jxr_decode.h"

/* (declared in a header that MuPDF keeps to itself) */
fz_pixmap *fz_load_jxr(fz_context *ctx, const unsigned char *data, size_t size);
void fz_load_jxr_info(fz_context *ctx, const unsigned char *data, size_t size, int *w, int *h, int *xres, int *yres, fz_colorspace **space);

/* the colours of the file's own profile, or the usual ones */
static fz_colorspace *colours_of(fz_context *ctx, const JXRPicture *picture)
{
	fz_colorspace *usual = picture->colours == 1 ? fz_device_gray(ctx) : picture->colours == 3 ? fz_device_rgb(ctx) : fz_device_cmyk(ctx);
	fz_colorspace *space = NULL;
	fz_buffer *profile = NULL;

	if (!picture->icc)
		return fz_keep_colorspace(ctx, usual);
	fz_var(space);
	fz_var(profile);
	fz_try(ctx)
	{
		profile = fz_new_buffer_from_copied_data(ctx, picture->icc, picture->icc_size);
		space = fz_new_icc_colorspace(ctx, fz_colorspace_type(ctx, usual), 0, NULL, profile);
	}
	fz_always(ctx)
		fz_drop_buffer(ctx, profile);
	fz_catch(ctx)
	{
		fz_rethrow_if(ctx, FZ_ERROR_SYSTEM);
		fz_report_error(ctx);
		return fz_keep_colorspace(ctx, usual);
	}
	return space;
}

void fz_load_jxr_info(fz_context *ctx, const unsigned char *data, size_t size, int *w, int *h, int *xres, int *yres, fz_colorspace **space)
{
	JXRPicture picture;

	if (jxr_read_header(data, size, &picture) != JXR_DEC_OK)
		fz_throw(ctx, FZ_ERROR_FORMAT, "JPEG XR picture that is damaged or of unknown colours");
	*w = (int)picture.width;
	*h = (int)picture.height;
	*xres = (int)(picture.xres + 0.5f);
	*yres = (int)(picture.yres + 0.5f);
	fz_try(ctx)
		*space = colours_of(ctx, &picture);
	fz_always(ctx)
		jxr_free(&picture);
	fz_catch(ctx)
		fz_rethrow(ctx);
}

fz_pixmap *fz_load_jxr(fz_context *ctx, const unsigned char *data, size_t size)
{
	JXRPicture picture;
	fz_colorspace *space = NULL;
	fz_pixmap *pixmap = NULL;
	unsigned int x, y;
	int i;

	if (jxr_read(data, size, &picture) != JXR_DEC_OK)
		fz_throw(ctx, FZ_ERROR_FORMAT, "cannot decode a JPEG XR picture");
	fz_var(space);
	fz_var(pixmap);
	fz_try(ctx)
	{
		const size_t row = (size_t)picture.width * (picture.colours + picture.alpha);
		space = colours_of(ctx, &picture);
		pixmap = fz_new_pixmap(ctx, space, (int)picture.width, (int)picture.height, NULL, picture.alpha);
		for (y = 0; y < picture.height; y++)
		{
			unsigned char *to = fz_pixmap_samples(ctx, pixmap) + (ptrdiff_t)y * fz_pixmap_stride(ctx, pixmap);
			memcpy(to, picture.samples + y * row, row);
			if (!picture.alpha || picture.premultiplied)
				continue;
			for (x = 0; x < picture.width; x++, to += picture.colours + 1)
				for (i = 0; i < picture.colours; i++)
					to[i] = (unsigned char)((to[i] * to[picture.colours] + 127) / 255);
		}
		fz_set_pixmap_resolution(ctx, pixmap, (int)(picture.xres + 0.5f), (int)(picture.yres + 0.5f));
	}
	fz_always(ctx)
	{
		fz_drop_colorspace(ctx, space);
		jxr_free(&picture);
	}
	fz_catch(ctx)
	{
		fz_drop_pixmap(ctx, pixmap);
		fz_rethrow(ctx);
	}
	return pixmap;
}
