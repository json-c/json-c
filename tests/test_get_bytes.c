#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json.h"

/* json_object_get_bytes() wrote through lenp without checking it, so a caller
 * that only wanted the pointer (and passed NULL, as it can for the other
 * length out-parameters in this API) crashed with a write to address zero. */
int main(void)
{
	struct json_object *clean = json_object_new_string("abc");
	struct json_object *nul = json_object_new_bytes("a\0b", 3, 1);
	size_t len = 12345;

	assert(clean != NULL);
	assert(nul != NULL);

	/* A NULL lenp must not crash, and must still return the bytes. */
	assert(strcmp(json_object_get_bytes(clean, NULL), "abc") == 0);
	assert(memcmp(json_object_get_bytes(nul, NULL), "a\0b", 3) == 0);

	/* A non-NULL lenp must still report the full byte length. */
	assert(json_object_get_bytes(clean, &len) != NULL && len == 3);
	assert(json_object_get_bytes(nul, &len) != NULL && len == 3);

	/* A non-string returns NULL and leaves lenp alone. */
	len = 12345;
	assert(json_object_get_bytes(json_object_new_int(1), &len) == NULL);
	assert(len == 12345);

	json_object_put(clean);
	json_object_put(nul);
	puts("PASS");
	return 0;
}
