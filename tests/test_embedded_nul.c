/*
 * Regression tests for strings with embedded NUL bytes created and
 * modified through the public string APIs:
 *   - json_object_new_bytes(..., 0) auto-detection must copy the bytes
 *     after the first NUL from the right source offset
 *   - json_object_new_string_len() must detect embedded NULs and set
 *     the embedded NUL flag, as documented
 *   - json_object_set_string_len() must keep the embedded NUL flag in
 *     sync with the new value in the growth (malloc) branch too
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "config.h"
#include <stdio.h>
#include <string.h>

#include "json.h"

static int failed = 0;

static void check(const char *name, int ok)
{
	printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
	if (!ok)
		failed++;
}

static int bytes_equal(struct json_object *o, const char *expected, size_t expected_len)
{
	size_t len = 0;
	const char *bytes = json_object_get_bytes(o, &len);
	if (o == NULL || bytes == NULL || len != expected_len)
		return 0;
	return memcmp(bytes, expected, expected_len) == 0;
}

static int ser_equal(struct json_object *o, const char *expected)
{
	const char *ser = json_object_to_json_string_ext(o, JSON_C_TO_STRING_PLAIN);
	return ser != NULL && strcmp(ser, expected) == 0;
}

int main(void)
{
	static const char aa_nul_bb[] = {'A', 'A', 0, 'B', 'B'};
	static const char nul_bc[] = {'\0', 'B', 'C'};
	static const char ab_nul[] = {'A', 'B', '\0'};
	static const char a_nul_b[] = {'A', 0, 'B'};
	static const char a_nul_b_nul_c[] = {'A', 0, 'B', 0, 'C'};
	static const char long_clean[] = "01234567890123456789012345678901234567890123456789";
	static const char long_embedded[] = {'0', '1', '2', 0, '4', '5', '6', '7', '8', '9',
	                                    '0', '1', 0, '3', '4', '5', '6', '7', '8', '9'};
	struct json_object *o, *copy;

	/* 1. json_object_new_bytes() with auto-detection (indicator 0) */
	o = json_object_new_bytes(aa_nul_bb, 5, 0);
	check("T1 new_bytes auto-detect copies bytes after first nul",
	      o != NULL && bytes_equal(o, aa_nul_bb, 5) && json_object_get_string_len(o) == 5 &&
	          json_object_has_embedded_nul(o) && json_object_get_string(o) == NULL &&
	          ser_equal(o, "\"AA\\u0000BB\""));
	json_object_put(o);

	/* 2. auto-detection with a NUL as the first and last byte */
	o = json_object_new_bytes(nul_bc, 3, 0);
	check("T2 new_bytes auto-detect leading nul",
	      o != NULL && bytes_equal(o, nul_bc, 3) && json_object_has_embedded_nul(o));
	json_object_put(o);

	o = json_object_new_bytes(ab_nul, 3, 0);
	check("T3 new_bytes auto-detect trailing nul",
	      o != NULL && bytes_equal(o, ab_nul, 3) && json_object_has_embedded_nul(o));
	json_object_put(o);

	/* 3. auto-detection with no NUL present */
	o = json_object_new_bytes("hello", 5, 0);
	check("T4 new_bytes auto-detect no nul",
	      o != NULL && bytes_equal(o, "hello", 5) && !json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) != NULL && strcmp(json_object_get_string(o), "hello") == 0);
	json_object_put(o);

	/* 4. explicit indicators still copy the whole string */
	o = json_object_new_bytes(aa_nul_bb, 5, 1);
	check("T5 new_bytes explicit has_nul=1",
	      o != NULL && bytes_equal(o, aa_nul_bb, 5) && json_object_has_embedded_nul(o));
	json_object_put(o);

	o = json_object_new_bytes("hello", 5, -1);
	check("T6 new_bytes explicit has_nul=-1",
	      o != NULL && bytes_equal(o, "hello", 5) && !json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) != NULL && strcmp(json_object_get_string(o), "hello") == 0);
	json_object_put(o);

	/* 5. json_object_new_string_len() must detect embedded nul bytes */
	o = json_object_new_string_len(aa_nul_bb, 5);
	check("T7 new_string_len sets embedded nul flag",
	      o != NULL && bytes_equal(o, aa_nul_bb, 5) && json_object_get_string_len(o) == 5 &&
	          json_object_has_embedded_nul(o) && json_object_get_string(o) == NULL &&
	          ser_equal(o, "\"AA\\u0000BB\""));
	json_object_put(o);

	o = json_object_new_string_len(a_nul_b_nul_c, 5);
	check("T8 new_string_len with multiple nuls",
	      o != NULL && bytes_equal(o, a_nul_b_nul_c, 5) && json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) == NULL);
	json_object_put(o);

	/* 6. json_object_deep_copy() keeps the bytes and the flag */
	o = json_object_new_string_len(aa_nul_bb, 5);
	copy = NULL;
	check("T9 deep_copy embedded string keeps bytes and flag",
	      json_object_deep_copy(o, &copy, NULL) == 0 && copy != NULL &&
	          bytes_equal(copy, aa_nul_bb, 5) && json_object_has_embedded_nul(copy) &&
	          json_object_get_string(copy) == NULL);
	json_object_put(copy);
	json_object_put(o);

	o = json_object_new_string("hello");
	copy = NULL;
	check("T10 deep_copy clean string",
	      json_object_deep_copy(o, &copy, NULL) == 0 && copy != NULL &&
	          bytes_equal(copy, "hello", 5) && !json_object_has_embedded_nul(copy) &&
	          json_object_get_string(copy) != NULL &&
	          strcmp(json_object_get_string(copy), "hello") == 0);
	json_object_put(copy);
	json_object_put(o);

	/* 7. json_object_set_string_len() growth branch updates the flag */
	o = json_object_new_string("x");
	check("T11 set_string_len grows inline string",
	      json_object_set_string_len(o, a_nul_b, 3) != 0 && bytes_equal(o, a_nul_b, 3) &&
	          json_object_get_string_len(o) == 3 && json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) == NULL && ser_equal(o, "\"A\\u0000B\""));
	json_object_put(o);

	o = json_object_new_string_len(long_clean, 50);
	check("T12 set_string_len shrink then grow to clean string clears flag",
	      json_object_set_string_len(o, a_nul_b, 3) != 0 && json_object_has_embedded_nul(o) &&
	          json_object_set_string_len(o, long_clean, 50) != 0 &&
	          bytes_equal(o, long_clean, 50) && json_object_get_string_len(o) == 50 &&
	          !json_object_has_embedded_nul(o) && json_object_get_string(o) != NULL &&
	          strcmp(json_object_get_string(o), long_clean) == 0);
	json_object_put(o);

	o = json_object_new_string("x");
	check("T13 set_string_len grow to longer embedded string keeps flag",
	      json_object_set_string_len(o, a_nul_b, 3) != 0 &&
	          json_object_set_string_len(o, long_embedded, 20) != 0 &&
	          bytes_equal(o, long_embedded, 20) && json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) == NULL);
	json_object_put(o);

	/* 8. other setters clear a previously set embedded nul flag */
	o = json_object_new_string("x");
	json_object_set_string_len(o, a_nul_b, 3);
	check("T14 set_string clears embedded nul flag",
	      json_object_set_string(o, "clean") != 0 && bytes_equal(o, "clean", 5) &&
	          json_object_get_string_len(o) == 5 && !json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) != NULL &&
	          strcmp(json_object_get_string(o), "clean") == 0);
	json_object_put(o);

	o = json_object_new_string("x");
	json_object_set_string_len(o, a_nul_b, 3);
	check("T15 set_string growth clears embedded nul flag",
	      json_object_set_string(o, long_clean) != 0 && bytes_equal(o, long_clean, 50) &&
	          json_object_get_string_len(o) == 50 && !json_object_has_embedded_nul(o) &&
	          json_object_get_string(o) != NULL &&
	          strcmp(json_object_get_string(o), long_clean) == 0);
	json_object_put(o);

	o = json_object_new_string("x");
	json_object_set_string_len(o, a_nul_b, 3);
	check("T16 set_string_len empty clears embedded nul flag",
	      json_object_set_string_len(o, "", 0) != 0 && json_object_get_string_len(o) == 0 &&
	          !json_object_has_embedded_nul(o) && json_object_get_string(o) != NULL &&
	          strcmp(json_object_get_string(o), "") == 0);
	json_object_put(o);

	if (failed)
	{
		printf("FAIL (%d checks failed)\n", failed);
		return 1;
	}
	puts("PASS");
	return 0;
}
