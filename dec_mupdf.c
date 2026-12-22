/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / document decoder filter, based on MuPDF
 *  (https://mupdf.com/): XPS and OpenXPS, comic books (CBZ, CBT), EPUB,
 *  FictionBook and Mobipocket.
 *
 *  Takes a whole document and outputs one raw RGB frame, its first page or the
 *  one asked for, as the PDF filter (poppler) does. PDF is left out on purpose, so that the two never
 *  compete for a file. page_render.c draws the page.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>
#include <stdlib.h>

#include "page_render.h"
#include "meta_json.h"

typedef struct
{
	/* the argument: the page to draw, from 1; 0 for the default, the first */
	u32 item;

	GF_FilterPid *ipid, *opid;
} GF_MUPDFDecCtx;

/* For the page: how many pages there are, and which one this is. The size of
 * the others is not told, since each would have to be opened, and the number
 * of pages of a book that has none of its own is not either. */
static void mupdfdec_tell(GF_FilterPid *pid, const PagePicture *pic, u32 item)
{
	JSONText j;
	memset(&j, 0, sizeof(j));
	json_put(&j, "{\"common\":{");
	if (item)
	{
		json_key(&j, "width");
		json_number(&j, pic->width);
		json_key(&j, "height");
		json_number(&j, pic->height);
	}
	if (pic->pages > 0)
	{
		json_key(&j, "contents");
		json_number(&j, pic->pages);
	}
	json_put(&j, "}");
	json_contents(&j, "page", pic->pages > 0 ? (u32)pic->pages : 0, item, 1);
	if (item)
	{
		json_key(&j, "shown");
		json_put(&j, "{");
		if (pic->label[0])
		{
			json_key(&j, "name");
			json_string(&j, pic->label, strlen(pic->label), !json_is_utf8((const unsigned char *)pic->label, strlen(pic->label)));
		}
		json_key(&j, "width");
		json_number(&j, pic->width);
		json_key(&j, "height");
		json_number(&j, pic->height);
		json_put(&j, "}");
	}
	json_put(&j, "}}");
	if (!j.failed)
		gf_filter_pid_set_property_str(pid, "Metadata", &PROP_STRING(j.text));
	json_free(&j);
}

/* MuPDF recognises most documents from their contents, and asks the name for the
 * others. The path of a file in a page may have no extension at all, so the
 * extension that GPAC found comes first. */
static void mupdfdec_name(GF_FilterPid *pid, char *buf, u32 buf_size)
{
	const GF_PropertyValue *p = gf_filter_pid_get_property(pid, GF_PROP_PID_FILE_EXT);

	if (p && p->value.string)
	{
		snprintf(buf, buf_size, "document.%s", p->value.string);
		return;
	}
	p = gf_filter_pid_get_property(pid, GF_PROP_PID_FILEPATH);
	if (!p)
		p = gf_filter_pid_get_property(pid, GF_PROP_PID_URL);
	snprintf(buf, buf_size, "%s", p && p->value.string ? p->value.string : "");
}

static GF_Err mupdfdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_MUPDFDecCtx *ctx = (GF_MUPDFDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));

	return GF_OK;
}

static GF_Err mupdfdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck;
	u8 *data, *output;
	u32 size, width, height;
	char name[GF_MAX_PATH];
	PagePicture pic;
	PageStatus status;
	GF_MUPDFDecCtx *ctx = (GF_MUPDFDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = (u8 *)gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}

	mupdfdec_name(ctx->ipid, name, sizeof(name));
	status = page_render(data, size, name, ctx->item, &pic);
	gf_filter_pid_drop_packet(ctx->ipid);

	if (status == PAGE_MISSING)
	{
		/* no picture, and the page is told why */
		GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[MuPDFDec] %s\n", pic.message));
		mupdfdec_tell(ctx->opid, &pic, 0);
		gf_filter_pid_set_eos(ctx->opid);
		return GF_EOS;
	}
	if (status != PAGE_OK)
	{
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[MuPDFDec] %s\n", pic.message));
		return status == PAGE_NO_MEMORY ? GF_OUT_OF_MEM : status == PAGE_NOT_SUPPORTED ? GF_NOT_SUPPORTED : GF_NON_COMPLIANT_BITSTREAM;
	}
	if (pic.message[0])
		GF_LOG(GF_LOG_WARNING, GF_LOG_CODEC, ("[MuPDFDec] %s\n", pic.message));

	width = (u32)pic.width;
	height = (u32)pic.height;
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(height));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(width * 3));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));

	mupdfdec_tell(ctx->opid, &pic, ctx->item ? ctx->item : 1);

	dst_pck = gf_filter_pck_new_alloc(ctx->opid, width * height * 3, &output);
	if (!dst_pck)
	{
		free(pic.rgb);
		return GF_OUT_OF_MEM;
	}
	memcpy(output, pic.rgb, (size_t)width * height * 3);
	free(pic.rgb);

	gf_filter_pck_set_cts(dst_pck, 0);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);

	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

static const GF_FilterCapability MUPDFDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "xps|oxps|cbz|cbt|epub|fb2|mobi|prc"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, 
				   "application/oxps|application/vnd.ms-xpsdocument|application/xps|application/vnd.comicbook+zip|application/x-cbz|application/x-cbt|"
				   "application/epub+zip|application/x-fictionbook+xml|application/x-fictionbook|application/x-mobipocket-ebook"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

#define OFFS(_n) #_n, offsetof(GF_MUPDFDecCtx, _n)
static const GF_FilterArgs MUPDFDecArgs[] =
	{
		{OFFS(item), "the page to draw, from 1; 0 for the first", GF_PROP_UINT, "0", NULL, 0},
		{0}};

GF_FilterRegister MUPDFDecoderRegister = {
	.name = "mupdfdec",
	GF_FS_SET_DESCRIPTION("Document decoder (XPS, CBZ, EPUB, FB2, MOBI)")
		GF_FS_SET_HELP("This filter renders a page of an XPS, CBZ, EPUB, FictionBook or Mobipocket document, the first unless item says otherwise, to a raw image using MuPDF.")
			.private_size = sizeof(GF_MUPDFDecCtx),
	.args = MUPDFDecArgs,
	SETCAPS(MUPDFDecCaps),
	.configure_pid = mupdfdec_configure_pid,
	.process = mupdfdec_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE mupdfdec_register(GF_FilterSession *session)
{
	return &MUPDFDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_mupdfdec(void) {
    gf_filter_auto_register("mupdfdec", mupdfdec_register);
}
