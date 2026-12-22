/*
 *  A page of an XPS, CBZ, EPUB, FictionBook or Mobipocket document, on
 *  white.
 *
 *  This file is part of the Bevara filters, AGPL-3.0-or-later as MuPDF is.
 */
#include "page_render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <mupdf/fitz.h>

/* Pages are measured in points, 72 to the inch: twice that for a legible text. */
#define PAGE_SCALE 2.0f
/* Larger pages are drawn smaller rather than refused. */
#define PAGE_MAX_PIXELS (48.0f * 1024 * 1024)
#define PAGE_MAX_SIDE 16000.0f

/* A comic's page is a picture and nothing else, to be given at its own size.
 * This device draws nothing: it looks at what the page is made of. */
typedef struct
{
	fz_device super;
	int pictures, others;
	float scale;
} look_device;

static void look_fill_image(fz_context *ctx, fz_device *dev, fz_image *image, fz_matrix ctm, float alpha, fz_color_params params)
{
	look_device *look = (look_device *)dev;
	const float w = hypotf(ctm.a, ctm.b);
	(void)ctx;
	(void)alpha;
	(void)params;
	look->pictures++;
	if (w > 0)
		look->scale = image->w / w;
}

static void look_path(fz_context *ctx, fz_device *dev, const fz_path *path, int even_odd, fz_matrix ctm, fz_colorspace *space, const float *color, float alpha, fz_color_params params)
{
	(void)ctx; (void)path; (void)even_odd; (void)ctm; (void)space; (void)color; (void)alpha; (void)params;
	((look_device *)dev)->others++;
}

static void look_stroke(fz_context *ctx, fz_device *dev, const fz_path *path, const fz_stroke_state *stroke, fz_matrix ctm, fz_colorspace *space, const float *color, float alpha, fz_color_params params)
{
	(void)ctx; (void)path; (void)stroke; (void)ctm; (void)space; (void)color; (void)alpha; (void)params;
	((look_device *)dev)->others++;
}

static void look_text(fz_context *ctx, fz_device *dev, const fz_text *text, fz_matrix ctm, fz_colorspace *space, const float *color, float alpha, fz_color_params params)
{
	(void)ctx; (void)text; (void)ctm; (void)space; (void)color; (void)alpha; (void)params;
	((look_device *)dev)->others++;
}

static void look_shade(fz_context *ctx, fz_device *dev, fz_shade *shade, fz_matrix ctm, float alpha, fz_color_params params)
{
	(void)ctx; (void)shade; (void)ctm; (void)alpha; (void)params;
	((look_device *)dev)->others++;
}

static float page_scale(fz_context *ctx, fz_page *page)
{
	look_device *look = fz_new_derived_device(ctx, look_device);
	float scale = PAGE_SCALE;

	look->super.fill_image = look_fill_image;
	look->super.fill_path = look_path;
	look->super.stroke_path = look_stroke;
	look->super.fill_text = look_text;
	look->super.fill_shade = look_shade;
	fz_try(ctx)
	{
		fz_run_page(ctx, page, &look->super, fz_identity, NULL);
		fz_close_device(ctx, &look->super);
		if (look->pictures == 1 && !look->others && look->scale > 0)
			scale = look->scale;
	}
	fz_always(ctx)
		fz_drop_device(ctx, &look->super);
	fz_catch(ctx)
		fz_rethrow(ctx);
	return scale;
}

static void say(void *user, const char *message)
{
	PagePicture *out = (PagePicture *)user;
	fz_strlcpy(out->message, message, sizeof(out->message));
}

PageStatus page_render(const unsigned char *data, size_t size, const char *name, unsigned int number, PagePicture *out)
{
	fz_context *ctx;
	fz_stream *stream = NULL;
	fz_document *doc = NULL;
	fz_page *page = NULL;
	fz_pixmap *picture = NULL;
	PageStatus status = PAGE_DAMAGED;
	unsigned char *rgb = NULL;
	int missing = 0;

	memset(out, 0, sizeof(*out));
	ctx = fz_new_context(NULL, NULL, FZ_STORE_DEFAULT);
	if (!ctx)
		return PAGE_NO_MEMORY;
	fz_set_warning_callback(ctx, say, out);
	fz_set_error_callback(ctx, say, out);

	fz_var(stream);
	fz_var(doc);
	fz_var(page);
	fz_var(picture);
	fz_var(rgb);
	fz_var(status);
	fz_var(missing);

	fz_try(ctx)
	{
		fz_register_document_handlers(ctx);
		stream = fz_open_memory(ctx, data, size);
		status = PAGE_NOT_SUPPORTED;
		doc = fz_open_document_with_stream(ctx, name, stream);
		if (fz_needs_password(ctx, doc))
			fz_throw(ctx, FZ_ERROR_UNSUPPORTED, "the document is locked");
		status = PAGE_DAMAGED;

		if (!fz_is_document_reflowable(ctx, doc))
			out->pages = fz_count_pages(ctx, doc);
		/* the pages of a book that has none of its own are laid out one chapter
		 * after the other, up to the one asked for */
		if (number > 1)
		{
			fz_location last = {0, 0};
			int chapter, before = 0;
			const int chapters = fz_count_chapters(ctx, doc);
			for (chapter = 0; chapter < chapters; chapter++)
			{
				const int count = fz_count_chapter_pages(ctx, doc, chapter);
				if (number - 1 < (unsigned int)(before + count))
				{
					last = fz_make_location(chapter, (int)(number - 1) - before);
					break;
				}
				before += count;
			}
			if (chapter == chapters)
			{
				missing = 1;
				out->pages = before;
				fz_throw(ctx, FZ_ERROR_ARGUMENT, "no page %u: the document has %d", number, before);
			}
			page = fz_load_chapter_page(ctx, doc, last.chapter, last.page);
		}
		else
			page = fz_load_page(ctx, doc, 0);
		{
			char rank[16];
			fz_page_label(ctx, page, out->label, sizeof(out->label));
			fz_snprintf(rank, sizeof(rank), "%d", number ? (int)number : 1);
			if (!strcmp(rank, out->label))
				out->label[0] = 0;
		}
		{
			const fz_rect box = fz_bound_page(ctx, page);
			const float w = box.x1 - box.x0, h = box.y1 - box.y0;
			float scale;
			int y, width, height;

			if (!(w > 0 && h > 0))
				fz_throw(ctx, FZ_ERROR_FORMAT, "nothing on the page");
			scale = page_scale(ctx, page);
			if (w * scale * h * scale > PAGE_MAX_PIXELS)
				scale = sqrtf(PAGE_MAX_PIXELS / (w * h));
			if (fz_max(w, h) * scale > PAGE_MAX_SIDE)
				scale = PAGE_MAX_SIDE / fz_max(w, h);

			picture = fz_new_pixmap_from_page(ctx, page, fz_scale(scale, scale), fz_device_rgb(ctx), 0);
			width = fz_pixmap_width(ctx, picture);
			height = fz_pixmap_height(ctx, picture);
			if (width <= 0 || height <= 0 || fz_pixmap_components(ctx, picture) != 3)
				fz_throw(ctx, FZ_ERROR_FORMAT, "nothing on the page");

			rgb = (unsigned char *)malloc((size_t)width * height * 3);
			if (!rgb)
				fz_throw(ctx, FZ_ERROR_SYSTEM, "out of memory");
			for (y = 0; y < height; y++)
				memcpy(rgb + (size_t)y * width * 3, fz_pixmap_samples(ctx, picture) + (ptrdiff_t)y * fz_pixmap_stride(ctx, picture), (size_t)width * 3);
			out->width = width;
			out->height = height;
			status = PAGE_OK;
		}
	}
	fz_always(ctx)
	{
		fz_drop_pixmap(ctx, picture);
		fz_drop_page(ctx, page);
		fz_drop_document(ctx, doc);
		fz_drop_stream(ctx, stream);
	}
	fz_catch(ctx)
	{
		if (fz_caught(ctx) == FZ_ERROR_SYSTEM)
			status = PAGE_NO_MEMORY;
		else if (missing)
			status = PAGE_MISSING;
		else if (status == PAGE_OK)
			status = PAGE_DAMAGED;
		fz_strlcpy(out->message, fz_caught_message(ctx), sizeof(out->message));
		fz_ignore_error(ctx);
	}
	fz_drop_context(ctx);

	if (status == PAGE_OK)
		out->rgb = rgb;
	else
		free(rgb);
	return status;
}
