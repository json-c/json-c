#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "json_pointer.h"

/*
 * Replacing or deleting a member releases the old value, and that release
 * can run a user delete callback, or drop the last reference of a reference
 * cycle, that frees the container being modified.  The container has to be
 * left in a consistent state before the release, and must not be touched
 * afterwards.
 *
 * json-c used to get that order wrong in four places, and a reference cycle
 * turned each of them into heap corruption:
 *
 *   json_object_object_add_ex()  put the old value, then wrote the new one
 *                                into the entry of the freed table
 *   array_list_put_idx()         freed the old element, then wrote into the
 *                                freed array
 *   array_list_del_idx()         freed the removed elements, then moved the
 *                                tail of the freed array
 *   lh_table_delete_entry()      freed the key and value while the entry was
 *                                still linked, so a cycle freed the key twice
 *
 * Callers must avoid creating cycles, but the cost of a cycle should be a
 * leak, not memory corruption.  The delete callback counts below make the
 * two replacement cases fail deterministically without a sanitizer; the
 * delete cases need ASan (or glibc's double free check) to report the
 * corruption.
 */

static int delete_count = 0;

static void count_delete(struct json_object *jso, void *userdata)
{
	(void)jso;
	(void)userdata;
	delete_count++;
}

/* A fresh value whose release is observable. */
static struct json_object *new_counted(int value)
{
	struct json_object *jso = json_object_new_int(value);
	assert(jso != NULL);
	json_object_set_userdata(jso, NULL, count_delete);
	return jso;
}

/* Control: replacing a member without a cycle releases the old value and
 * keeps the new one. */
static void test_replace_without_cycle(void)
{
	json_object *obj = json_object_new_object();
	struct json_object *old = new_counted(1);
	struct json_object *newobj = new_counted(2);

	assert(obj != NULL);
	assert(json_object_object_add(obj, "k", old) == 0);
	delete_count = 0;
	assert(json_object_object_add(obj, "k", newobj) == 0);
	assert(delete_count == 1); /* the old value, exactly once */
	assert(json_object_object_get(obj, "k") == newobj);
	json_object_put(obj);
	assert(delete_count == 2); /* the new value on teardown */
}

/* json_object_object_add_ex(): the old value is an ancestor of the entry
 * being replaced, so putting it frees the table the entry lives in. */
static void test_object_replace_cycle(void)
{
	json_object *root = json_tokener_parse("{\"a\":{\"b\":[1,2,{\"~\":3}]}}");
	struct json_object *val;

	assert(root != NULL);
	/* Store the document inside its own subtree, then hand the only
	 * reference to the caller over to that member. */
	assert(json_pointer_set(&root, "/a/b/2/~0", root) == 0);
	delete_count = 0;
	val = new_counted(42);
	assert(json_pointer_set(&root, "/a/b/2/~0", val) == 0);
	/* Releasing the old value tore down the whole document, including the
	 * new value that the entry had already been given. */
	assert(delete_count == 1);
	/* root is gone, so there is nothing left to put. */
}

/* array_list_put_idx(): the old element is part of a cycle through the
 * array, so releasing it frees the array. */
static void test_array_replace_cycle(void)
{
	json_object *arr = json_object_new_array();
	json_object *inner = json_object_new_object();

	assert(arr != NULL);
	assert(inner != NULL);
	assert(json_object_array_add(arr, inner) == 0);
	assert(json_object_object_add(inner, "back", arr) == 0);
	delete_count = 0;
	assert(json_object_array_put_idx(arr, 0, new_counted(1)) == 0);
	/* Releasing the old element tore down the array, including the new
	 * element that the slot had already been given. */
	assert(delete_count == 1);
	/* arr is gone, so there is nothing left to put. */
}

/* lh_table_delete_entry(): the value being deleted is part of a cycle
 * through the object, so releasing it frees the table while the entry is
 * still linked, and the key is freed a second time. */
static void test_object_delete_cycle(void)
{
	json_object *outer = json_object_new_object();
	json_object *inner = json_object_new_object();

	assert(outer != NULL);
	assert(inner != NULL);
	assert(json_object_object_add(outer, "inner", inner) == 0);
	assert(json_object_object_add(inner, "back", outer) == 0);
	delete_count = 0;
	json_object_set_userdata(inner, NULL, count_delete);
	json_object_object_del(outer, "inner");
	assert(delete_count == 1);
	/* outer was released through the cycle, so there is nothing to put. */
}

/* array_list_del_idx(): the removed element is part of a cycle through the
 * array, so releasing it frees the array whose tail is then moved. */
static void test_array_delete_cycle(void)
{
	json_object *arr = json_object_new_array();
	json_object *inner = json_object_new_object();

	assert(arr != NULL);
	assert(inner != NULL);
	assert(json_object_array_add(arr, inner) == 0);
	assert(json_object_array_add(arr, new_counted(7)) == 0);
	assert(json_object_object_add(inner, "back", arr) == 0);
	delete_count = 0;
	assert(json_object_array_del_idx(arr, 0, 1) == 0);
	/* Releasing the removed element tore down the array and its tail. */
	assert(delete_count == 1);
	/* arr is gone, so there is nothing left to put. */
}

/* The same, with more than one element removed, to cover the temporary
 * buffer path. */
static void test_array_delete_many_cycle(void)
{
	json_object *arr = json_object_new_array();
	json_object *inner = json_object_new_object();
	int ii;

	assert(arr != NULL);
	assert(inner != NULL);
	assert(json_object_array_add(arr, inner) == 0);
	assert(json_object_object_add(inner, "back", arr) == 0);
	for (ii = 0; ii < 20; ii++)
		assert(json_object_array_add(arr, new_counted(ii)) == 0);
	delete_count = 0;
	assert(json_object_array_del_idx(arr, 0, 20) == 0);
	/* All twenty counted values were released, either as removed elements
	 * or with the array that the cycle tore down. */
	assert(delete_count == 20);
	/* arr is gone, so there is nothing left to put. */
}

int main(void)
{
	test_replace_without_cycle();
	test_object_replace_cycle();
	test_array_replace_cycle();
	test_object_delete_cycle();
	test_array_delete_cycle();
	test_array_delete_many_cycle();
	puts("PASS");
	return 0;
}
