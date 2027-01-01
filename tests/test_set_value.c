#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "json.h"

int main(int argc, char **argv)
{
	json_object *tmp = json_object_new_int(123);
	assert(json_object_get_int(tmp) == 123);
	json_object_set_int(tmp, 321);
	assert(json_object_get_int(tmp) == 321);
	printf("INT PASSED\n");
	json_object_set_int64(tmp, (int64_t)321321321);
	assert(json_object_get_int64(tmp) == 321321321);
	json_object_set_int64(tmp, INT64_MIN);
	assert(strcmp(json_object_to_json_string(tmp), "-9223372036854775808") == 0);
	json_object_set_int64(tmp, 0);
	assert(strcmp(json_object_to_json_string(tmp), "0") == 0);
	json_object_put(tmp);
	printf("INT64 PASSED\n");
	tmp = json_object_new_uint64(123);
	assert(json_object_get_boolean(tmp) == 1);
	assert(json_object_get_int(tmp) == 123);
	assert(json_object_get_int64(tmp) == 123);
	assert(json_object_get_uint64(tmp) == 123);
	assert(json_object_get_double(tmp) == 123.000000);
	json_object_set_uint64(tmp, (uint64_t)321321321);
	assert(json_object_get_uint64(tmp) == 321321321);
	json_object_set_uint64(tmp, 9223372036854775808U);
	assert(json_object_get_int(tmp) == INT32_MAX);
	assert(json_object_get_uint64(tmp) == 9223372036854775808U);
	json_object_set_uint64(tmp, UINT64_MAX);
	assert(strcmp(json_object_to_json_string(tmp), "18446744073709551615") == 0);
	json_object_put(tmp);
	printf("UINT64 PASSED\n");
	tmp = json_object_new_boolean(1);
	assert(json_object_get_boolean(tmp) == 1);
	json_object_set_boolean(tmp, 0);
	assert(json_object_get_boolean(tmp) == 0);
	json_object_set_boolean(tmp, 1);
	assert(json_object_get_boolean(tmp) == 1);
	json_object_put(tmp);
	printf("BOOL PASSED\n");
	tmp = json_object_new_double(12.34);
	assert(json_object_get_double(tmp) == 12.34);
	json_object_set_double(tmp, 34.56);
	assert(json_object_get_double(tmp) == 34.56);
	json_object_set_double(tmp, 6435.34);
	assert(json_object_get_double(tmp) == 6435.34);
	json_object_set_double(tmp, 2e21);
	assert(json_object_get_int(tmp) == INT32_MAX);
	assert(json_object_get_int64(tmp) == INT64_MAX);
	assert(json_object_get_uint64(tmp) == UINT64_MAX);
	json_object_set_double(tmp, -2e21);
	assert(json_object_get_int(tmp) == INT32_MIN);
	assert(json_object_get_int64(tmp) == INT64_MIN);
	assert(json_object_get_uint64(tmp) == 0);
	json_object_put(tmp);
	printf("DOUBLE PASSED\n");
#define SHORT "SHORT"
#define MID "A MID STRING"
//             12345678901234567890123456789012....
#define HUGE "A string longer than 32 chars as to check non local buf codepath"
	tmp = json_object_new_string(MID);
	assert(strcmp(json_object_get_string(tmp), MID) == 0);
	assert(strcmp(json_object_to_json_string(tmp), "\"" MID "\"") == 0);
	json_object_set_string(tmp, SHORT);
	assert(strcmp(json_object_get_string(tmp), SHORT) == 0);
	assert(strcmp(json_object_to_json_string(tmp), "\"" SHORT "\"") == 0);
	json_object_set_string(tmp, HUGE);
	assert(strcmp(json_object_get_string(tmp), HUGE) == 0);
	assert(strcmp(json_object_to_json_string(tmp), "\"" HUGE "\"") == 0);
	json_object_set_string(tmp, SHORT);
	assert(strcmp(json_object_get_string(tmp), SHORT) == 0);
	assert(strcmp(json_object_to_json_string(tmp), "\"" SHORT "\"") == 0);

	// Set an empty string a couple times to try to trigger
	// a case that used to leak memory.
	json_object_set_string(tmp, "");
	json_object_set_string(tmp, HUGE);
	json_object_set_string(tmp, "");
	json_object_set_string(tmp, HUGE);

	json_object_put(tmp);

	// Set a value that is a suffix of the current one, so the source
	// overlaps the destination, for both the inline and the heap buffer.
	tmp = json_object_new_string(MID);
	json_object_set_string(tmp, json_object_get_string(tmp) + 2);
	assert(strcmp(json_object_get_string(tmp), &MID[2]) == 0);
	json_object_set_string(tmp, HUGE);
	json_object_set_string(tmp, json_object_get_string(tmp) + 2);
	assert(strcmp(json_object_get_string(tmp), &HUGE[2]) == 0);
	json_object_set_string_len(tmp, json_object_get_string(tmp) + 1, 5);
	assert(strcmp(json_object_get_string(tmp), "tring") == 0);
	// A longer value that starts inside the current heap buffer: the
	// buffer is replaced, so it must not be freed before the copy.
	// The length includes the trailing NUL, so the new value has an
	// embedded NUL.
	json_object_set_string(tmp, HUGE);
	json_object_set_string_len(tmp, json_object_get_string(tmp), (int)strlen(HUGE) + 1);
	{
		size_t bytes_len = 0;
		const char *bytes = json_object_get_bytes(tmp, &bytes_len);
		assert(json_object_has_embedded_nul(tmp));
		assert(json_object_get_string(tmp) == NULL);
		assert(bytes != NULL && bytes_len == strlen(HUGE) + 1);
		assert(memcmp(bytes, HUGE, strlen(HUGE) + 1) == 0);
	}
	assert(json_object_get_string_len(tmp) == (int)strlen(HUGE) + 1);
	json_object_put(tmp);
	// The same for a longer value that starts inside the inline buffer.
	tmp = json_object_new_string(SHORT);
	json_object_set_string_len(tmp, json_object_get_string(tmp), (int)strlen(SHORT) + 1);
	{
		size_t bytes_len = 0;
		const char *bytes = json_object_get_bytes(tmp, &bytes_len);
		assert(json_object_has_embedded_nul(tmp));
		assert(json_object_get_string(tmp) == NULL);
		assert(bytes != NULL && bytes_len == strlen(SHORT) + 1);
		assert(memcmp(bytes, SHORT, strlen(SHORT) + 1) == 0);
	}
	json_object_put(tmp);
	printf("STRING PASSED\n");

#define STR "STR"
#define DOUBLE "123.123"
#define DOUBLE_E "12E+3"
#define DOUBLE_STR "123.123STR"
#define DOUBLE_OVER "1.8E+308"
#define DOUBLE_OVER_NEGATIVE "-1.8E+308"
	tmp = json_object_new_string(STR);
	assert(json_object_get_double(tmp) == 0.0);
	json_object_set_string(tmp, DOUBLE);
	assert(json_object_get_double(tmp) == 123.123000);
	json_object_set_string(tmp, DOUBLE_E);
	assert(json_object_get_double(tmp) == 12000.000000);
	json_object_set_string(tmp, DOUBLE_STR);
	assert(json_object_get_double(tmp) == 0.0);
	json_object_set_string_len(tmp, "12.5\0x", 6);
	errno = 0;
	assert(json_object_get_double(tmp) == 0.0);
	assert(errno == EINVAL);
	json_object_set_string(tmp, DOUBLE_OVER);
	assert(json_object_get_double(tmp) == 0.0);
	json_object_set_string(tmp, DOUBLE_OVER_NEGATIVE);
	assert(json_object_get_double(tmp) == 0.0);
	json_object_put(tmp);
	printf("STRINGTODOUBLE PASSED\n");

	tmp = json_tokener_parse("1.234");
	json_object_set_double(tmp, 12.3);
	const char *serialized = json_object_to_json_string(tmp);
	if (getenv("JSONC_TEST_TRACE") != NULL)
		// This output might be different on different systems
		fprintf(stderr, "%s\n", serialized);
	assert(strncmp(serialized, "12.3", 4) == 0);
	json_object_put(tmp);
	printf("PARSE AND SET PASSED\n");

	printf("PASSED\n");
	return 0;
}
