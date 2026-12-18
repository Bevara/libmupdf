/*
 *  C library functions that MuPDF and its codecs call but that the player's
 *  solvers do not all export: without these the module still loads, but the
 *  first call would end it. A native build keeps its own C library.
 *
 *  This file is part of the Bevara filters, AGPL-3.0-or-later as MuPDF is.
 */
#ifdef __EMSCRIPTEN__

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <wchar.h>

#include "jxr_decode.h"

/* ---- numbers ---- */

float acosf(float x) { return (float)acos(x); }
float atan2f(float y, float x) { return (float)atan2(y, x); }
float cosf(float x) { return (float)cos(x); }
float expf(float x) { return (float)exp(x); }
float ldexpf(float x, int n) { return (float)ldexp(x, n); }
float sinf(float x) { return (float)sin(x); }
float tanf(float x) { return (float)tan(x); }

/* exact: each step takes the largest multiple y * 2^n off x */
float fmodf(float x, float y)
{
	double a = __builtin_fabs(x);
	const double b = __builtin_fabs(y);
	if (b == 0 || a != a || b != b || a > 3.4028234663852886e38)
		return __builtin_nanf("");
	if (b > 3.4028234663852886e38)
		return x;
	while (a >= b)
	{
		double step = b;
		while (step <= a / 2)
			step *= 2;
		a -= step;
	}
	return (float)__builtin_copysign(a, x);
}

int __fpclassifyf(float x)
{
	union { float f; unsigned i; } u = { x };
	const unsigned e = u.i >> 23 & 0xff;
	if (!e)
		return u.i << 1 ? FP_SUBNORMAL : FP_ZERO;
	return e == 0xff ? (u.i << 9 ? FP_NAN : FP_INFINITE) : FP_NORMAL;
}

/* ---- strings ---- */

char *strpbrk(const char *s, const char *any)
{
	for (; *s; s++)
		if (strchr(any, *s))
			return (char *)s;
	return NULL;
}

size_t wcslen(const wchar_t *s)
{
	size_t n = 0;
	while (s[n])
		n++;
	return n;
}

char *strerror(int error)
{
	static char text[32];
	snprintf(text, sizeof(text), "error %d", error);
	return text;
}

/* ---- the rest ---- */

/* the dates of a document: none is drawn */
struct tm *gmtime(const time_t *t)
{
	static struct tm epoch;
	(void)t;
	epoch.tm_year = 70;
	epoch.tm_mday = 1;
	return &epoch;
}

/* (documents come from memory, and no file is written) */
FILE *fdopen(int fd, const char *mode) { (void)fd; (void)mode; return NULL; }
off_t ftello(FILE *f) { (void)f; return -1; }
int ftruncate(int fd, off_t size) { (void)fd; (void)size; return -1; }
int setvbuf(FILE *f, char *buf, int mode, size_t size) { (void)f; (void)buf; (void)mode; (void)size; return 0; }
int putc(int c, FILE *f) { return fwrite(&c, 1, 1, f) == 1 ? c & 0xff : EOF; }

/* (jxrlib's reading and writing of files, which the decoder never uses) */
int feof(FILE *f) { (void)f; return 1; }
int puts(const char *s) { (void)s; return 0; }
char *tmpnam(char *s) { (void)s; return NULL; }
int rand(void) { return 0; }

void __assert_fail(const char *what, const char *file, int line, const char *function)
{
	jxr_assertion_failed();
	fprintf(stderr, "[MuPDFDec] %s:%d: %s: %s\n", file, line, function, what);
	abort();
}

/* (codecs leave this way when an error has no handler; MuPDF gives them all one) */
void exit(int code) { (void)code; abort(); }

#endif
