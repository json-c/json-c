#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json.h"

/* json_object_has_embedded_nul() returned the raw _json_type_embedded_nul bit
 * (16) instead of the 1 that its documentation promises, so callers that
 * compared the result against 1, or asserted on it, took the wrong branch for
 * a string that does contain a nul. */
int main(void)
{
	struct json_object *nul = json_object_new_bytes("a\0b", 3, 1);
	struct json_object *clean = json_object_new_string("abc");

	assert(nul != NULL);
	assert(clean != NULL);

	/* Exactly 1 for a string with an embedded nul, exactly 0 otherwise. */
	assert(json_object_has_embedded_nul(nul) == 1);
	assert(json_object_has_embedded_nul(clean) == 0);
	assert(json_object_has_embedded_nul(NULL) == 0);
	assert(json_object_has_embedded_nul(json_object_new_int(1)) == 0);

	/* The flag survives the setters that preserve or change the content. */
	assert(json_object_set_string_len(nul, "c\0d", 3) == 1);
	assert(json_object_has_embedded_nul(nul) == 1);
	assert(json_object_set_string(nul, "clean") == 1);
	assert(json_object_has_embedded_nul(nul) == 0);

	json_object_put(nul);
	json_object_put(clean);
	json_object_put(json_object_new_int(1));
	puts("PASS");
	return 0;
}
