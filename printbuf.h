/*
 * $Id: printbuf.h,v 1.4 2006/01/26 02:16:28 mclark Exp $
 *
 * Copyright (c) 2004, 2005 Metaparadigm Pte. Ltd.
 * Michael Clark <michael@metaparadigm.com>
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See COPYING for details.
 *
 *
 * Copyright (c) 2008-2009 Yahoo! Inc.  All rights reserved.
 * The copyrights to the contents of this file are licensed under the MIT License
 * (https://www.opensource.org/licenses/mit-license.php)
 */

/**
 * @file
 * @brief Internal string buffer handling.  Unless you're writing a
 *        json_object_to_json_string_fn implementation for use with
 *        json_object_set_serializer() direct use of this is not
 *        recommended.
 */
#ifndef _json_c_printbuf_h_
#define _json_c_printbuf_h_

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include "json_inttypes.h"

#ifndef JSON_EXPORT
#if defined(_MSC_VER) && defined(JSON_C_DLL)
#define JSON_EXPORT __declspec(dllexport)
#else
#define JSON_EXPORT extern
#endif
#endif

/* C89 compilers such as VS2013 have no "inline" keyword, so the helper below
 * is plain static there, like the inline helpers in linkhash.h. */
#if !defined(__cplusplus) && (!defined(__STDC_VERSION__) || (__STDC_VERSION__ < 199901L))
#define _JSON_C_PRINTBUF_INLINE
#else
#define _JSON_C_PRINTBUF_INLINE inline
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct printbuf
{
	char *buf;
	int bpos;
	int size;
};
typedef struct printbuf printbuf;

JSON_EXPORT struct printbuf *printbuf_new(void);

/* As an optimization, printbuf_memappend_fast() is defined as a macro
 * that handles copying data if the buffer is large enough; otherwise
 * it invokes printbuf_memappend() which performs the heavy
 * lifting of realloc()ing the buffer and copying data.
 *
 * Your code should not use printbuf_memappend() directly unless it
 * checks the return code. Use printbuf_memappend_fast() instead.
 * The source may point into p->buf, including a region that overlaps the
 * appended destination.
 */
JSON_EXPORT int printbuf_memappend(struct printbuf *p, const char *buf, int size);

#define printbuf_memappend_fast(p, bufptr, bufsize)                        \
	do                                                                 \
	{                                                                  \
		if (((p)->size - (p)->bpos) > (bufsize))                   \
		{                                                          \
			memcpy((p)->buf + (p)->bpos, (bufptr), (bufsize)); \
			(p)->bpos += (bufsize);                            \
			(p)->buf[(p)->bpos] = '\0';                        \
		}                                                          \
		else                                                       \
		{                                                          \
			printbuf_memappend((p), (bufptr), (bufsize));      \
		}                                                          \
	} while (0)

#define printbuf_length(p) ((p)->bpos)

/**
 * Add the add_len count of bytes to the total number of bytes used by pb.
 * The caller is responsible for ensuring that this does not extend beyond
 * the total allocated size of the buffer.
 *
 * @see printbuf_makeavail()
 */
static _JSON_C_PRINTBUF_INLINE void printbuf_append_length(struct printbuf *pb, size_t add_len)
{
	/* bpos and size are ints, so an oversized add_len would wrap bpos
	 * negative and corrupt every later operation on the buffer.  Leave
	 * the buffer unchanged instead, like the other printbuf helpers
	 * that reject oversized requests with EFBIG. */
	if (pb->bpos < 0 || pb->size < 0 || pb->bpos > pb->size ||
	    add_len > (size_t)(pb->size - pb->bpos))
	{
		errno = EFBIG;
		return;
	}
	pb->bpos += (int)add_len;
}

/**
 * Set the total number of bytes used by pb to total_len.
 * The caller is responsible for ensuring that this does not extend beyond
 * the total allocated size of the buffer.
 * If shrinking the total length, the caller is responsible for setting a '\0'
 * byte after whatever data remains.
 *
 * @see printbuf_makeavail()
 */
static _JSON_C_PRINTBUF_INLINE void printbuf_set_length(struct printbuf *pb, size_t total_len)
{
	if (pb->size < 0 || total_len > (size_t)pb->size)
	{
		errno = EFBIG;
		return;
	}
	pb->bpos = (int)total_len;
}

/**
 * Return a pointer to first byte of data stored in the pb.
 * Always returns a valid pointer, but the byte it points to might
 * not be initialized if nothing has been added to the printbuf yet.
 */
static _JSON_C_PRINTBUF_INLINE char *printbuf_start(struct printbuf *pb)
{
	return pb->buf;
}

/**
 * Return a pointer to the byte after any data already stored in pb.
 *
 * @see printbuf_makeavail()
 */
static _JSON_C_PRINTBUF_INLINE char *printbuf_end(struct printbuf *pb)
{
	return &pb->buf[pb->bpos];
}

/**
 * Results in a compile error if the argument is not a string literal.
 */
#define _printbuf_check_literal(mystr) ("" mystr)

/**
 * This is an optimization wrapper around printbuf_memappend() that is useful
 * for appending string literals. Since the size of string constants is known
 * at compile time, using this macro can avoid a costly strlen() call. This is
 * especially helpful when a constant string must be appended many times. If
 * you got here because of a compilation error caused by passing something
 * other than a string literal, use printbuf_memappend_fast() in conjunction
 * with strlen().
 *
 * See also:
 *   printbuf_memappend_fast()
 *   printbuf_memappend()
 *   sprintbuf()
 */
#define printbuf_strappend(pb, str) \
	printbuf_memappend((pb), _printbuf_check_literal(str), sizeof(str) - 1)

/**
 * Set len bytes of the buffer to charvalue, starting at offset offset.
 * Similar to calling memset(x, charvalue, len);
 *
 * The memory allocated for the buffer is extended as necessary.
 *
 * If offset is -1, this starts at the end of the current data in the buffer.
 */
JSON_EXPORT int printbuf_memset(struct printbuf *pb, int offset, int charvalue, int len);

/**
 * Formatted print to printbuf.
 *
 * This function is the most expensive of the available functions for appending
 * string data to a printbuf and should be used only where convenience is more
 * important than speed. Avoid using this function in high performance code or
 * tight loops; in these scenarios, consider using snprintf() with a static
 * buffer in conjunction with one of the printbuf_*append() functions.
 * Format arguments may point into p->buf, including when appending the
 * formatted result grows the buffer.
 *
 * See also:
 *   printbuf_memappend_fast()
 *   printbuf_memappend()
 *   printbuf_strappend()
 */
JSON_EXPORT int sprintbuf(struct printbuf *p, const char *msg, ...);

JSON_EXPORT void printbuf_reset(struct printbuf *p);

JSON_EXPORT void printbuf_free(struct printbuf *p);

/**
 * Ensure that pb has a total size of at least min_size bytes.
 *
 * @see printbuf_makeavail()
 * @return 0 on success, -1 otherwise
 */
JSON_EXPORT int printbuf_extend(struct printbuf *p, int min_size);

/**
 * Ensure that pb has at least min_avail bytes available.
 * This can be used to pre-allocate bytes in pb and write to them
 * directly using the pointer from `printbuf_end(pb)`.  Note that the
 * caller is required to preserve invariants, including a terminating '\0'.
 *
 * @see printbuf_extend()
 * @see printbuf_append_length()
 * @return 0 on success, -1 otherwise
 */
static _JSON_C_PRINTBUF_INLINE int printbuf_makeavail(struct printbuf *pb, int min_size)
{
	if (min_size < 0 || min_size > INT_MAX - pb->bpos)
		return printbuf_extend(pb, -1);
	return printbuf_extend(pb, pb->bpos + min_size);
}



#ifdef __cplusplus
}
#endif

#endif
