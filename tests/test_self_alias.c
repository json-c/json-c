#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>

#include "json.h"

/* Replacing the document with itself (json_pointer_set(&root, "", root))
 * used to json_object_put() the root and store the freed pointer back,
 * leaving the document dangling: a use-after-free / double-free.  The same
 * applies to re-inserting an array element into its own slot via
 * json_object_array_put_idx(), and to re-adding an object member under its
 * own key via json_object_object_add().  These tests pin the no-op
 * behaviour for all three entry points, plus rejection of adding an
 * array to itself via the array entry points.
 */

static int delete_was_called = 0;
static void note_delete(struct json_object *jso, void *userdata)
{
	(void)jso;
	(void)userdata;
	delete_was_called = 1;
}

int main(void)
{
	struct json_object *root, *inner;

	/* 1. json_pointer_set(&root, "", root) must be a safe no-op. */
	root = json_object_new_object();
	json_object_object_add(root, "a", json_object_new_int(1));
	assert(json_pointer_set(&root, "", root) == 0);
	assert(json_object_get_type(root) == json_type_object);
	assert(json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN) != NULL);
	json_object_put(root);

	/* 2. json_pointer_setf(&root, root, "") must be a safe no-op. */
	root = json_object_new_object();
	json_object_object_add(root, "a", json_object_new_int(1));
	assert(json_pointer_setf(&root, root, "") == 0);
	assert(json_object_get_type(root) == json_type_object);
	json_object_put(root);

	/* 3. json_object_array_put_idx(arr, i, arr[i]) must be a safe no-op. */
	root = json_object_new_array();
	json_object_array_add(root, json_object_new_int(1));
	inner = json_object_array_get_idx(root, 0);
	assert(json_object_array_put_idx(root, 0, inner) == 0);
	assert(json_object_array_length(root) == 1);
	assert(json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN) != NULL);
	json_object_put(root);

	/* 4. json_object_object_add(obj, key, obj[key]) must be a safe no-op.
	 * The delete callback fires exactly when the refcount reaches zero, so
	 * it tells us whether the stored value was destroyed behind the entry.
	 */
	root = json_object_new_object();
	inner = json_object_new_int(1);
	json_object_set_userdata(inner, NULL, &note_delete);
	json_object_object_add(root, "a", inner);
	delete_was_called = 0;
	assert(json_object_object_add(root, "a", inner) == 0);
	assert(!delete_was_called);
	assert(json_object_object_get(root, "a") == inner);
	assert(json_object_get_int(inner) == 1);
	assert(json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN) != NULL);
	json_object_put(root);
	assert(delete_was_called);

	/* 5. Adding an array to itself must be rejected, mirroring the
	 * "trivial loop" check in json_object_object_add_ex().  Without it
	 * the array contains itself and serialization recurses until the
	 * stack overflows.
	 */
	root = json_object_new_array();
	json_object_array_add(root, json_object_new_int(1));
	assert(json_object_array_add(root, root) == -1);
	assert(json_object_array_insert_idx(root, 0, root) == -1);
	assert(json_object_array_put_idx(root, 0, root) == -1);
	assert(json_object_array_length(root) == 1);
	assert(json_object_get_int(json_object_array_get_idx(root, 0)) == 1);
	assert(json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN) != NULL);
	json_object_put(root);

	puts("PASS");
	return 0;
}
