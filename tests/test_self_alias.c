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
 * json_object_array_put_idx().  json_object_object_add_ex() already guards
 * this class ("trivial loop"); these tests pin the equivalent behaviour for
 * the pointer and array entry points.
 */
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

	puts("PASS");
	return 0;
}
