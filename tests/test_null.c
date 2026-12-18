/*
 * Tests if binary strings are supported.
 */

#ifdef NDEBUG
#undef NDEBUG
#endif
#include "config.h"
#include <stdio.h>
#include <string.h>

#include "json_inttypes.h"
#include "json_object.h"
#include "json_tokener.h"

int main(void)
{
	/* this test has a space after the null character. check that it's still included */
	const char *input = " \0 ";
	const char *expected = "\" \\u0000 \"";
	struct json_object *string = json_object_new_string_len(input, 3);
	const char *json = json_object_to_json_string(string);

	int strings_match = !strcmp(expected, json);
	int retval = 0;
	if (strings_match)
	{
		printf("JSON write result is correct: %s\n", json);
		puts("PASS");
	}
	else
	{
		puts("JSON write result doesn't match expected string");
		printf("expected string: ");
		puts(expected);
		printf("parsed string:   ");
		puts(json);
		puts("FAIL");
		retval = 1;
	}
	json_object_put(string);

	/* A string with an embedded nul, held in a separately allocated buffer
	 * because an earlier value was too long for the inline one: putting it
	 * must free that buffer too (run under valgrind to check). */
	string = json_object_new_string("x");
	json_object_set_string(string, "a value that is too long for the inline buffer");
	json_object_set_string_len(string, input, 3);
	printf("nul in a separate buffer: has_embedded_nul=%d\n",
	       json_object_has_embedded_nul(string) != 0);
	json_object_put(string);

	struct json_tokener *tok;
	tok = json_tokener_new();
	json_tokener_set_flags(tok, JSON_TOKENER_ALLOW_EMBEDDED_NUL);
	struct json_object *parsed_str = json_tokener_parse_ex(tok, expected, -1);
	if (parsed_str)
	{
		int parsed_len = json_object_get_string_len(parsed_str);
		size_t returned_len;
		const char *parsed_cstr = json_object_get_string(parsed_str);
		if (parsed_cstr != NULL)
		{
			printf("ERROR, json_object_get_string returning non-NULL: %s\n", parsed_cstr);
		}
		parsed_cstr = json_object_get_bytes(parsed_str, &returned_len);
		if ((size_t)parsed_len != returned_len)
		{
			printf("ERROR: json_object_get_bytes returned length %zu != json_object_get_string_len() %d\n", returned_len, parsed_len);
		}
		int ii;
		printf("Re-parsed object string len=%d, chars=[", parsed_len);
		for (ii = 0; ii < parsed_len; ii++)
		{
			printf("%s%d", (ii ? ", " : ""), (int)parsed_cstr[ii]);
		}
		puts("]");
		json_object_put(parsed_str);
	}
	else
	{
		puts("ERROR: failed to parse");
	}
	json_tokener_free(tok);
	return retval;
}
