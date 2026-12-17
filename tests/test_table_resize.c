#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json.h"
#include "linkhash.h"

/*
 * lh_table_resize() with a new_size smaller than the contents need makes the
 * rehash loop grow the new table further (a nested resize).  The resized
 * table then recorded the requested size instead of the size of the array it
 * actually kept, so its size no longer matched its table: lookups probed only
 * the first t->size slots and missed every entry beyond them, and later
 * inserts added duplicate keys because their lookup missed.
 */
int main(void)
{
	char key[64];
	int i, missing;
	struct json_object *obj = json_object_new_object();
	struct lh_table *table;

	assert(obj != NULL);
	table = json_object_get_object(obj);
	assert(table != NULL);

	for (i = 0; i < 40; i++)
	{
		snprintf(key, sizeof(key), "k%d", i);
		assert(json_object_object_add(obj, key, NULL) == 0);
	}

	/* Ask for a table far too small for its contents. */
	assert(lh_table_resize(table, 4) == 0);

	/* Every key must still be findable, and the length must be unchanged. */
	missing = 0;
	for (i = 0; i < 40; i++)
	{
		snprintf(key, sizeof(key), "k%d", i);
		if (!json_object_object_get_ex(obj, key, NULL))
			missing++;
	}
	if (missing)
	{
		fprintf(stderr, "FAIL: %d of 40 keys unreachable after resize (size=%d)\n",
		        missing, table->size);
		return 1;
	}
	assert(json_object_object_length(obj) == 40);

	/* Re-adding an existing key must replace it, not add a duplicate. */
	snprintf(key, sizeof(key), "k0");
	assert(json_object_object_add(obj, key, NULL) == 0);
	assert(json_object_object_length(obj) == 40);

	json_object_put(obj);
	puts("PASS");
	return 0;
}
