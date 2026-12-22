/*
 *  A page of a document, drawn by MuPDF: what the filter asks of the
 *  library, free of GPAC's types so that it also builds natively.
 *
 *  This file is part of the Bevara filters, AGPL-3.0-or-later as MuPDF is.
 */
#ifndef PAGE_RENDER_H
#define PAGE_RENDER_H

#include <stddef.h>

typedef enum
{
	PAGE_OK = 0,
	PAGE_NO_MEMORY,
	PAGE_NOT_SUPPORTED, /* not a document that MuPDF reads, or a locked one */
	PAGE_DAMAGED,
	PAGE_MISSING /* the document has fewer pages: "pages" tells how many */
} PageStatus;

typedef struct
{
	unsigned char *rgb; /* width * height * 3 bytes, to free() */
	int width, height;
	int pages; /* 0 when counting them would mean laying the whole book out */
	char label[64]; /* the page's own number, "iv", when it is not its rank */
	char message[256];
} PagePicture;

/* name: a file name or just ".ext", a hint for what the contents do not tell
 * number: from 1; 0 for the first page */
PageStatus page_render(const unsigned char *data, size_t size, const char *name, unsigned int number, PagePicture *out);

#endif
