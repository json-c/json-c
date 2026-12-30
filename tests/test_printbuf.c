#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debug.h"
#include "printbuf.h"

static void test_basic_printbuf_memset(void);
static void test_printbuf_memset_length(void);

#ifndef __func__
/* VC++ compat */
#define __func__ __FUNCTION__
#endif

static void test_basic_printbuf_memset(void)
{
	struct printbuf *pb;

	printf("%s: starting test\n", __func__);
	pb = printbuf_new();
	sprintbuf(pb, "blue:%d", 1);
	printbuf_memset(pb, -1, 'x', 52);
	printf("Buffer contents:%.*s\n", printbuf_length(pb), pb->buf);
	printbuf_free(pb);
	printf("%s: end test\n", __func__);
}

static void test_printbuf_memset_length(void)
{
	struct printbuf *pb;

	printf("%s: starting test\n", __func__);
	pb = printbuf_new();
	printbuf_memset(pb, -1, ' ', 0);
	printbuf_memset(pb, -1, ' ', 0);
	printbuf_memset(pb, -1, ' ', 0);
	printbuf_memset(pb, -1, ' ', 0);
	printbuf_memset(pb, -1, ' ', 0);
	printf("Buffer length: %d\n", printbuf_length(pb));
	printbuf_memset(pb, -1, ' ', 2);
	printbuf_memset(pb, -1, ' ', 4);
	printbuf_memset(pb, -1, ' ', 6);
	printf("Buffer length: %d\n", printbuf_length(pb));
	printbuf_memset(pb, -1, ' ', 6);
	printf("Buffer length: %d\n", printbuf_length(pb));
	printbuf_memset(pb, -1, ' ', 8);
	printbuf_memset(pb, -1, ' ', 10);
	printbuf_memset(pb, -1, ' ', 10);
	printbuf_memset(pb, -1, ' ', 10);
	printbuf_memset(pb, -1, ' ', 20);
	printf("Buffer length: %d\n", printbuf_length(pb));

	// No length change should occur
	printbuf_memset(pb, 0, 'x', 30);
	printf("Buffer length: %d\n", printbuf_length(pb));

	// This should extend it by one.
	printbuf_memset(pb, 0, 'x', printbuf_length(pb) + 1);
	printf("Buffer length: %d\n", printbuf_length(pb));

	// Reject offset + len == INT_MAX so size_needed + 1 cannot overflow.
	errno = 0;
	assert(printbuf_memset(pb, INT_MAX, 'x', 0) == -1);
	assert(errno == EFBIG);

	printbuf_free(pb);
	printf("%s: end test\n", __func__);
}

static void test_printbuf_memappend(int *before_resize);
static void test_printbuf_memappend(int *before_resize)
{
	struct printbuf *pb;
	int initial_size;

	printf("%s: starting test\n", __func__);
	pb = printbuf_new();
	printf("Buffer length: %d\n", printbuf_length(pb));

	initial_size = pb->size;

	while (pb->size == initial_size)
	{
		printbuf_memappend_fast(pb, "x", 1);
	}
	*before_resize = printbuf_length(pb) - 1;
	printf("Appended %d bytes for resize: [%s]\n", *before_resize + 1, pb->buf);

	printbuf_reset(pb);
	printbuf_memappend_fast(pb, "bluexyz123", 3);
	printf("Partial append: %d, [%s]\n", printbuf_length(pb), pb->buf);

	char with_nulls[] = {'a', 'b', '\0', 'c'};
	printbuf_reset(pb);
	printbuf_memappend_fast(pb, with_nulls, (int)sizeof(with_nulls));
	printf("With embedded \\0 character: %d, [%s]\n", printbuf_length(pb), pb->buf);

	printbuf_free(pb);
	pb = printbuf_new();
	char *data = malloc(*before_resize);
	memset(data, 'X', *before_resize);
	printbuf_memappend_fast(pb, data, *before_resize);
	printf("Append to just before resize: %d, [%s]\n", printbuf_length(pb), pb->buf);

	free(data);
	printbuf_free(pb);

	pb = printbuf_new();
	data = malloc(*before_resize + 1);
	memset(data, 'X', *before_resize + 1);
	printbuf_memappend_fast(pb, data, *before_resize + 1);
	printf("Append to just after resize: %d, [%s]\n", printbuf_length(pb), pb->buf);

	free(data);
	printbuf_free(pb);

	/* The size argument is an expression: all of it has to be compared
	 * with the free space, or the buffer isn't grown before the copy. */
	int whole = 1;
	pb = printbuf_new();
	data = malloc(*before_resize + 10);
	memset(data, 'X', *before_resize + 10);
	printbuf_memappend_fast(pb, data, whole ? *before_resize + 10 : 1);
	printf("Append with a conditional size: %d, buffer large enough: %s\n", printbuf_length(pb),
	       pb->size > printbuf_length(pb) ? "yes" : "no");

	free(data);
	printbuf_free(pb);

#define SA_TEST_STR "XXXXXXXXXXXXXXXX"
	pb = printbuf_new();
	printbuf_strappend(pb, SA_TEST_STR);
	printf("Buffer size after printbuf_strappend(): %d, [%s]\n", printbuf_length(pb), pb->buf);
	printbuf_free(pb);
#undef SA_TEST_STR

	printf("%s: end test\n", __func__);
}

static void test_printbuf_self_append(void);
static void test_printbuf_self_append(void)
{
	struct printbuf *pb;
	char *data;
	int data_size;
	int i;
	int initial_size;

	printf("%s: starting test\n", __func__);
	pb = printbuf_new();
	assert(pb != NULL);
	initial_size = pb->size;
	data_size = initial_size / 2 + 1;
	data = malloc(data_size);
	assert(data != NULL);
	memset(data, 'X', data_size);
	assert(printbuf_memappend(pb, data, data_size) == data_size);
	free(data);
	assert(pb->size == initial_size);

	assert(printbuf_memappend(pb, pb->buf, pb->bpos) == data_size);
	assert(pb->size > initial_size);
	assert(pb->bpos == data_size * 2);
	for (i = 0; i < pb->bpos; i++)
		assert(pb->buf[i] == 'X');
	assert(pb->buf[pb->bpos] == '\0');

	printbuf_free(pb);

	/* Formatted arguments may also point into a buffer that must grow. */
	pb = printbuf_new();
	assert(pb != NULL);
	initial_size = pb->size;
	data_size = initial_size - 2;
	data = malloc(data_size);
	assert(data != NULL);
	memset(data, 'X', data_size);
	assert(printbuf_memappend(pb, data, data_size) == data_size);
	free(data);
	assert(pb->size == initial_size);

	assert(sprintbuf(pb, "%s", pb->buf + 1) == data_size - 1);
	assert(pb->size > initial_size);
	assert(pb->bpos == data_size * 2 - 1);
	for (i = 0; i < pb->bpos; i++)
		assert(pb->buf[i] == 'X');
	assert(pb->buf[pb->bpos] == '\0');

	printbuf_free(pb);
	printf("%s: end test\n", __func__);
}

static void test_sprintbuf(int before_resize);
static void test_sprintbuf(int before_resize)
{
	struct printbuf *pb;
	const char *max_char =
	    "if string is greater than stack buffer, then use dynamic string"
	    " with vasprintf.  Note: some implementation of vsnprintf return -1 "
	    " if output is truncated whereas some return the number of bytes that "
	    " would have been written - this code handles both cases.";

	printf("%s: starting test\n", __func__);
	pb = printbuf_new();
	printf("Buffer length: %d\n", printbuf_length(pb));

	char *data = malloc(before_resize + 1 + 1);
	memset(data, 'X', before_resize + 1 + 1);
	data[before_resize + 1] = '\0';
	sprintbuf(pb, "%s", data);
	free(data);
	printf("sprintbuf to just after resize(%d+1): %d, [%s], strlen(buf)=%d\n", before_resize,
	       printbuf_length(pb), pb->buf, (int)strlen(pb->buf));

	printbuf_reset(pb);
	sprintbuf(pb, "plain");
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);

	sprintbuf(pb, "%d", 1);
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);

	sprintbuf(pb, "%d", INT_MAX);
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);

	sprintbuf(pb, "%d", INT_MIN);
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);

	sprintbuf(pb, "%s", "%s");
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);

	sprintbuf(pb, max_char);
	printf("%d, [%s]\n", printbuf_length(pb), pb->buf);
	printbuf_free(pb);
	printf("%s: end test\n", __func__);
}

static void test_extend(void);
/*
 * Test that extending a printbuf and using the available bytes works properly
 */
static void test_extend(void)
{
	const char *somedata = "12345678901234567890";
	const char *moredata = "abcdef";
	int ret;
	size_t old_size;
	struct printbuf *pb;
	printf("%s: starting test\n", __func__);
	pb = printbuf_new();

	ret = printbuf_extend(pb, 0);
	printf("printbuf_extend(pb, 0) = %d, newsize = %d\n", ret, pb->size);
	fflush(stdout);
	assert(ret == 0);

	ret = printbuf_extend(pb, 64);
	printf("printbuf_extend(pb, 64) = %d, newsize = %d\n", ret, pb->size);
	fflush(stdout);
	assert(ret == 0);

	ret = printbuf_memappend(pb, somedata, strlen(somedata));
	printf("printbuf_memappend(...) = %d\n", ret);
	fflush(stdout);
	assert((size_t)ret == strlen(somedata));

	old_size = pb->size;
	ret = printbuf_makeavail(pb, 64);
	printf("After printbuf_makeavail(pb, 64) = %d\n", ret);
	fflush(stdout);
	assert(ret == 0);
	assert((size_t)pb->size > old_size);

	strcpy(printbuf_end(pb), moredata);
	printbuf_append_length(pb, strlen(moredata));

	printf("After direct append: %s\n", printbuf_start(pb));

	// This does _not_ add a '\0'
	printbuf_set_length(pb, printbuf_length(pb) - 2);
	printf("After length shrink: %s\n", printbuf_start(pb));

	printbuf_end(pb)[0] = '\0';
	printf("After length shrink and terminate: %s\n", printbuf_start(pb));

	ret = printbuf_extend(pb, 4096);
	printf("printbuf_extend(pb, 4096) = %d\n", ret);
	fflush(stdout);
	assert(ret == 0);

	old_size = pb->size;
	ret = printbuf_extend(pb, 1);  // does not shrink the buffer
	printf("printbuf_extend(pb, 1) = %d\n", ret);
	fflush(stdout);
	assert((size_t)pb->size == old_size);

	assert(pb->bpos > 0);
	assert(printbuf_makeavail(pb, 0) == 0);
	assert((size_t)pb->size == old_size);

	/* Reject bpos + min_size overflows and negative sizes instead of
	 * wrapping negative and reporting success without growing pb. */
	errno = 0;
	assert(printbuf_makeavail(pb, INT_MAX) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_makeavail(pb, INT_MAX - pb->bpos + 1) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_makeavail(pb, INT_MAX - pb->bpos) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_makeavail(pb, -1) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_extend(pb, -1) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_extend(pb, INT_MIN) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	errno = 0;
	assert(printbuf_extend(pb, INT_MAX) == -1);
	assert(errno == EFBIG);
	assert((size_t)pb->size == old_size);

	/* Oversized lengths must not wrap bpos negative; the buffer is
	 * left unchanged and errno is set, matching the other helpers. */
	{
		int old_bpos = pb->bpos;

		errno = 0;
		printbuf_append_length(pb, (size_t)INT_MAX + 10);
		assert(pb->bpos == old_bpos);
		assert(errno == EFBIG);

		errno = 0;
		printbuf_set_length(pb, (size_t)INT_MAX + 10);
		assert(pb->bpos == old_bpos);
		assert(errno == EFBIG);
	}

	printbuf_free(pb);
	printf("%s: end test\n", __func__);
}

int main(int argc, char **argv)
{
	int before_resize = 0;

	MC_SET_DEBUG(1);

	test_basic_printbuf_memset();
	printf("========================================\n");
	test_printbuf_memset_length();
	printf("========================================\n");
	test_printbuf_memappend(&before_resize);
	printf("========================================\n");
	test_printbuf_self_append();
	printf("========================================\n");
	test_sprintbuf(before_resize);
	printf("========================================\n");
	test_extend();
	printf("========================================\n");

	return 0;
}
