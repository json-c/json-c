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
 * own key via json_object_object_add().  These tests pin that the stored
 * value survives for all three entry points.
 *
 * A caller that follows the ownership rules hands over a reference of its
 * own (e.g. json_object_get(arr[i])).  That reference must still be
 * released, otherwise the value is leaked when the container is freed;
 * cases 5-9 check that.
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

	/* 5. json_object_object_add(obj, key, json_object_get(obj[key])) must
	 * release the reference that was handed over.
	 */
	root = json_object_new_object();
	inner = json_object_new_int(1);
	json_object_set_userdata(inner, NULL, &note_delete);
	json_object_object_add(root, "a", inner);
	assert(json_object_object_add(root, "a", json_object_get(inner)) == 0);
	assert(json_object_object_get(root, "a") == inner);
	delete_was_called = 0;
	json_object_put(root);
	assert(delete_was_called);

	/* 6. json_object_array_put_idx(arr, i, json_object_get(arr[i])) */
	root = json_object_new_array();
	inner = json_object_new_int(1);
	json_object_set_userdata(inner, NULL, &note_delete);
	json_object_array_add(root, inner);
	assert(json_object_array_put_idx(root, 0, json_object_get(inner)) == 0);
	assert(json_object_array_get_idx(root, 0) == inner);
	delete_was_called = 0;
	json_object_put(root);
	assert(delete_was_called);

	/* 7. json_pointer_set(&root, "", json_object_get(root)) */
	root = json_object_new_object();
	json_object_set_userdata(root, NULL, &note_delete);
	assert(json_pointer_set(&root, "", json_object_get(root)) == 0);
	delete_was_called = 0;
	json_object_put(root);
	assert(delete_was_called);

	/* 8. json_pointer_setf(&root, json_object_get(root), "") */
	root = json_object_new_object();
	json_object_set_userdata(root, NULL, &note_delete);
	assert(json_pointer_setf(&root, json_object_get(root), "") == 0);
	delete_was_called = 0;
	json_object_put(root);
	assert(delete_was_called);

	/* 9. json_patch_apply() hands over a reference to the patch's "value";
	 * when that is the node already at "path" it must be released too.
	 */
	{
		struct json_object *patch, *op;
		root = json_object_new_object();
		inner = json_object_new_int(1);
		json_object_set_userdata(inner, NULL, &note_delete);
		json_object_object_add(root, "a", inner);
		op = json_object_new_object();
		json_object_object_add(op, "op", json_object_new_string("replace"));
		json_object_object_add(op, "path", json_object_new_string("/a"));
		json_object_object_add(op, "value", json_object_get(inner));
		patch = json_object_new_array();
		json_object_array_add(patch, op);
		assert(json_patch_apply(NULL, patch, &root, NULL) == 0);
		assert(json_object_object_get(root, "a") == inner);
		json_object_put(patch);
		delete_was_called = 0;
		json_object_put(root);
		assert(delete_was_called);
	}

	puts("PASS");
	return 0;
}
