#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json.h"
#include "linkhash.h"
#include "snprintf_compat.h"

/*
 * lh_table_resize() rehashes every entry into a new table, so that table has
 * to be large enough that none of those inserts triggers another resize.  The
 * size is known before the rehash and has to be raised to fit the contents up
 * front: otherwise a nested resize grows the array past the size the function
 * reports, lookups then probe only the first t->size slots and miss every
 * entry beyond them, and later inserts of those keys add duplicates because
 * their lookup missed.
 */
int main(void)
{
	char key[64];
	int i, n, missing;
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

	/* The size must have been raised to fit the contents, so the entries sit
	 * below the load factor threshold instead of asking for another resize. */
	assert((double)json_object_object_length(obj) < (double)table->size * LH_LOAD_FACTOR);

	/* Re-adding an existing key must replace it, not add a duplicate. */
	snprintf(key, sizeof(key), "k0");
	assert(json_object_object_add(obj, key, NULL) == 0);
	assert(json_object_object_length(obj) == 40);

	json_object_put(obj);

	/* The same for a range of counts, to cover the size calculation at the
	 * boundaries of the load factor. */
	for (n = 1; n <= 64; n++)
	{
		struct json_object *o = json_object_new_object();
		struct lh_table *tt = json_object_get_object(o);
		assert(o != NULL);
		assert(tt != NULL);
		for (i = 0; i < n; i++)
		{
			snprintf(key, sizeof(key), "x%d", i);
			assert(json_object_object_add(o, key, NULL) == 0);
		}
		assert(lh_table_resize(tt, 4) == 0);
		for (i = 0; i < n; i++)
		{
			snprintf(key, sizeof(key), "x%d", i);
			if (!json_object_object_get_ex(o, key, NULL))
			{
				fprintf(stderr, "FAIL: n=%d, key %s unreachable (size=%d)\n", n, key,
				        tt->size);
				return 1;
			}
		}
		assert((double)n < (double)tt->size * LH_LOAD_FACTOR);
		json_object_put(o);
	}

	puts("PASS");
	return 0;
}
