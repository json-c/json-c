/*
 * Regression test: json_object_to_json_string*() must not report success
 * when a printbuf append failed (for example under memory pressure, or
 * EFBIG once the buffer would pass INT_MAX).
 *
 * The serializers append structural characters (braces, quotes, commas,
 * colons, "null") with printbuf_strappend(), whose result used to be
 * ignored.  When one of those appends failed the character was dropped and
 * nothing stopped the serializer: a later append that fits in the space
 * that is already allocated needs no allocation, so it was still written.
 * The caller got a non-NULL result containing malformed JSON: a missing
 * quote turns a string into a bare token, a missing comma merges two
 * members, a missing brace truncates the document.  Every append in the
 * serializers is now checked, so a failed append makes the whole
 * serialization fail and return NULL.
 *
 * Like test_tokener_oom.c this provides its own malloc/calloc/realloc/free/
 * strdup/vasprintf to inject a failure at every allocation step, so it is
 * not built on platforms where replacing the C runtime allocator is
 * unreliable (Windows, macOS).
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"

/*
 * Counting bump allocator, as in test_tokener_oom.c: freed memory is not
 * reused, but every allocation and release is accounted so leaks are visible
 * as a non-zero live count.
 */
#define ARENA_SIZE (4 * 1024 * 1024)

static union {
	long double align;
	void *ptr;
	char bytes[ARENA_SIZE];
} arena_u;

static size_t arena_off;
static size_t live_count;
static size_t alloc_seq;
static size_t fail_at;

static void *oom_alloc(size_t size)
{
	/* keep payloads 16-byte aligned, with a size header in front, and
	 * round the whole block up so the next one starts aligned too */
	size_t header = (sizeof(size_t) + 15) & ~(size_t)15;
	size_t need = (header + size + 15) & ~(size_t)15;

	alloc_seq++;
	if (fail_at && alloc_seq == fail_at)
		return NULL;
	if (arena_off + need > ARENA_SIZE)
	{
		fputs("test_serialize_oom: arena exhausted\n", stderr);
		abort();
	}
	{
		unsigned char *base = (unsigned char *)arena_u.bytes + arena_off;
		arena_off += need;
		*(size_t *)base = size;
		live_count++;
		return base + header;
	}
}

static void oom_release(void *ptr)
{
	if (!ptr)
		return;
	assert(live_count > 0);
	live_count--;
	/* bump allocator: memory is not reused */
}

static size_t oom_size_of(void *ptr)
{
	unsigned char *base = (unsigned char *)ptr;
	size_t header = (sizeof(size_t) + 15) & ~(size_t)15;
	return *(size_t *)(base - header);
}

void *malloc(size_t size)
{
	if (size == 0)
		size = 1;
	return oom_alloc(size);
}

void *calloc(size_t nmemb, size_t size)
{
	size_t total;
	void *p;

	if (nmemb != 0 && size > (size_t)-1 / nmemb)
		return NULL;
	total = nmemb * size;
	if (total == 0)
		total = 1;
	p = oom_alloc(total);
	if (p)
		memset(p, 0, total);
	return p;
}

void *realloc(void *ptr, size_t size)
{
	void *np;
	size_t old_size;

	if (!ptr)
		return malloc(size);
	if (size == 0)
	{
		oom_release(ptr);
		return NULL;
	}
	np = oom_alloc(size);
	if (!np)
		return NULL; /* original pointer stays valid */
	old_size = oom_size_of(ptr);
	memcpy(np, ptr, old_size < size ? old_size : size);
	oom_release(ptr);
	return np;
}

void free(void *ptr)
{
	oom_release(ptr);
}

char *strdup(const char *s)
{
	size_t len = strlen(s) + 1;
	char *p = (char *)oom_alloc(len);

	if (!p)
		return NULL;
	memcpy(p, s, len);
	return p;
}

int vasprintf(char **strp, const char *fmt, va_list ap)
{
	va_list ap2;
	int len;
	char *p;

	va_copy(ap2, ap);
	len = vsnprintf(NULL, 0, fmt, ap2);
	va_end(ap2);
	if (len < 0)
	{
		*strp = NULL;
		return -1;
	}
	p = (char *)oom_alloc((size_t)len + 1);
	if (!p)
	{
		*strp = NULL;
		return -1;
	}
	vsnprintf(p, (size_t)len + 1, fmt, ap);
	*strp = p;
	return len;
}

static const char *test_docs[] = {
	/* objects, arrays, strings, numbers, booleans and nulls, so every
	 * structural append in the object, array and string serializers runs */
	"{\"a\":1,\"b\":[true,false,null],\"c\":{\"d\":\"str\",\"e\":123}}",
	"[[1,2],[3,[4,5]],{\"x\":\"y\"}]",
	"{\"k\":{\"nested\":{\"deeper\":[\"s\",1.5,-2,true]}}}",
	"[\"a string that is long enough to need a heap buffer\",\"another one\",{\"k\":9}]",
	"{\"u\":\"\\u00e9\\u0041\",\"n\":-42,\"big\":18446744073709551615}",
	/* quotes, backslashes, control characters and an embedded NUL exercise
	 * the quote appends around json_escape_str() */
	"{\"esc\":\"a\\\"b\\\\c\\u0001\\u00e9\",\"arr\":[\"\\u0000\"]}",
	"{}",
	"[]",
};

static const int test_flags[] = {
    JSON_C_TO_STRING_PLAIN,
    JSON_C_TO_STRING_SPACED,
    JSON_C_TO_STRING_PRETTY,
    JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_PRETTY_TAB,
    JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_NOZERO,
    /* ANSI colour codes make the output unparsable, so these are only
     * compared against the reference output, not round-tripped */
    JSON_C_TO_STRING_PLAIN | JSON_C_TO_STRING_COLOR,
    JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_COLOR | JSON_C_TO_STRING_NOZERO,
};

#define MAX_OUTPUT (64 * 1024)
static char reference[MAX_OUTPUT];

/* One of the documents has an embedded NUL, which is only parsed with
 * JSON_TOKENER_ALLOW_EMBEDDED_NUL.  Returns NULL if an injected allocation
 * failure hit the parse. */
static struct json_object *parse(const char *doc)
{
	struct json_tokener *tok = json_tokener_new();
	struct json_object *obj;

	if (tok == NULL)
		return NULL;
	json_tokener_set_flags(tok, JSON_TOKENER_ALLOW_EMBEDDED_NUL);
	obj = json_tokener_parse_ex(tok, doc, -1);
	json_tokener_free(tok);
	return obj;
}

static int is_valgrind(void)
{
	const char *ld_preload = getenv("LD_PRELOAD");
	return (ld_preload != NULL && strstr(ld_preload, "vgpreload") != NULL);
}

/* Serialize with allocation failures injected at every step in turn, and
 * verify that a non-NULL result is always byte-identical to the reference
 * serialization, i.e. that no append was silently dropped. */
static int check_doc(const char *doc, int flags, size_t max_failures)
{
	size_t n;
	int saw_serializer_failure = 0;
	int colored = (flags & JSON_C_TO_STRING_COLOR) != 0;

	/* Reference output, with no failure injected. */
	arena_off = 0;
	live_count = 0;
	alloc_seq = 0;
	fail_at = 0;
	{
		struct json_object *obj = parse(doc);
		const char *out;

		assert(obj != NULL);
		out = json_object_to_json_string_ext(obj, flags);
		assert(out != NULL);
		assert(strlen(out) + 1 <= sizeof(reference));
		memcpy(reference, out, strlen(out) + 1);

		/* The reference itself must round-trip to an equal object. */
		if (!colored)
		{
			struct json_object *rt = parse(reference);
			assert(rt != NULL);
			assert(json_object_equal(obj, rt));
			json_object_put(rt);
		}
		json_object_put(obj);
		assert(live_count == 0);
	}

	for (n = 1; n <= max_failures; n++)
	{
		struct json_object *obj;
		const char *out;

		arena_off = 0;
		live_count = 0;
		alloc_seq = 0;
		fail_at = n;

		obj = parse(doc);
		if (obj == NULL)
			continue; /* the failure hit the parse, not the serializer */

		out = json_object_to_json_string_ext(obj, flags);
		if (out == NULL)
		{
			/* An append failed and the serializer reported it. */
			saw_serializer_failure = 1;
		}
		else if (strcmp(out, reference) != 0)
		{
			fprintf(stderr,
			        "MALFORMED: doc '%s', flags 0x%x, failing allocation %zu: "
			        "serialization reported success but differs from the "
			        "reference output\n  reference: %s\n  got:       %s\n",
			        doc, flags, n, reference, out);
			json_object_put(obj);
			return 0;
		}

		json_object_put(obj);
		if (live_count != 0)
		{
			fprintf(stderr,
			        "LEAK: doc '%s', flags 0x%x, failing allocation %zu: "
			        "%zu allocation(s) left\n",
			        doc, flags, n, live_count);
			return 0;
		}
	}

	if (!saw_serializer_failure)
	{
		fprintf(stderr,
		        "test_serialize_oom: no allocation failure reached the "
		        "serializer for doc '%s', flags 0x%x (max_failures %zu)\n",
		        doc, flags, max_failures);
		return 0;
	}
	return 1;
}

int main(void)
{
	size_t doc_i, flag_i;

	if (is_valgrind())
	{
		/* The custom malloc/free handling here doesn't work well
		   with valgrind, just pretend this test worked. */
		printf("PASS\n");
		return 0;
	}

	for (doc_i = 0; doc_i < sizeof(test_docs) / sizeof(test_docs[0]); doc_i++)
		for (flag_i = 0; flag_i < sizeof(test_flags) / sizeof(test_flags[0]);
		     flag_i++)
			if (!check_doc(test_docs[doc_i], test_flags[flag_i], 400))
				return 1;

	fail_at = 0;
	puts("PASS");
	return 0;
}
