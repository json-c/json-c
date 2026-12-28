/*
 * Copyright (c) 2021 Alexandru Ardelean.
 * Copyright (c) 2023 Eric Hawicz
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See COPYING for details.
 */

#include "config.h"

#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "json_patch.h"
#include "json_object_private.h"
#include "json_pointer_private.h"
#include "linkhash.h"

#include <limits.h>
#ifndef SIZE_T_MAX
#if SIZEOF_SIZE_T == SIZEOF_INT
#define SIZE_T_MAX UINT_MAX
#elif SIZEOF_SIZE_T == SIZEOF_LONG
#define SIZE_T_MAX ULONG_MAX
#elif SIZEOF_SIZE_T == SIZEOF_LONG_LONG
#define SIZE_T_MAX ULLONG_MAX
#else
#error Unable to determine size of size_t
#endif
#endif

#define _set_err(_errval, _errmsg) do { \
	patch_error->errno_code = (_errval); \
	patch_error->errmsg = (_errmsg); \
	errno = 0;  /* To avoid confusion */ \
} while (0)

#define _set_err_from_ptrget(_errval, _fieldname) do { \
	patch_error->errno_code = (_errval); \
	patch_error->errmsg = (_errval) == ENOENT ? \
		"Did not find element referenced by " _fieldname " field" : \
		"Invalid " _fieldname " field"; \
	errno = 0;  /* To avoid confusion */ \
} while(0)

/**
 * JavaScript Object Notation (JSON) Patch
 *   RFC 6902 - https://tools.ietf.org/html/rfc6902
 */

/* RFC 6902 compares numbers by value, including inside arrays and objects.
 * json_object_equal() deliberately distinguishes integer and double objects.
 */
static int json_patch_equal(struct json_object *a, struct json_object *b)
{
	enum json_type type_a = json_object_get_type(a);
	enum json_type type_b = json_object_get_type(b);

	if (a == b)
		return 1;

	if ((type_a == json_type_int && type_b == json_type_double) ||
	    (type_a == json_type_double && type_b == json_type_int))
	{
		struct json_object *integer = type_a == json_type_int ? a : b;
		struct json_object *floating = type_a == json_type_double ? a : b;
		double d = json_object_get_double(floating);
		int64_t i = json_object_get_int64(integer);
		uint64_t u;

		/* Check the range before casting, then reject fractional values and
		 * integers that would lose precision when converted to double.
		 */
		if (i < 0)
			return d >= (double)INT64_MIN && d < 0 && (int64_t)d == i && (double)i == d;

		u = json_object_get_uint64(integer);
		/* As in json_object_get_uint64(), the rounded upper bound is exclusive. */
		return d >= 0 && d < (double)UINT64_MAX && (uint64_t)d == u && (double)u == d;
	}

	if (type_a != type_b)
		return 0;

	if (type_a == json_type_array)
	{
		size_t i, len = json_object_array_length(a);
		if (len != json_object_array_length(b))
			return 0;
		for (i = 0; i < len; i++)
		{
			if (!json_patch_equal(json_object_array_get_idx(a, i),
			                      json_object_array_get_idx(b, i)))
				return 0;
		}
		return 1;
	}

	if (type_a == json_type_object)
	{
		struct json_object_iter iter;
		struct json_object *value;
		if (json_object_object_length(a) != json_object_object_length(b))
			return 0;
		json_object_object_foreachC(a, iter)
		{
			if (!json_object_object_get_ex(b, iter.key, &value) ||
			    !json_patch_equal(iter.val, value))
				return 0;
		}
		return 1;
	}

	return json_object_equal(a, b);
}

static int json_patch_apply_test(struct json_object **res,
                                 struct json_object *patch_elem,
                                 const char *path, struct json_patch_error *patch_error)
{
	struct json_object *value1, *value2;

	if (!json_object_object_get_ex(patch_elem, "value", &value1)) {
		_set_err(EINVAL, "Patch object does not contain a 'value' field");
		return -1;
	}

	if (json_pointer_get(*res, path, &value2))
	{
		_set_err_from_ptrget(errno, "path");
		return -1;
	}

	if (!json_patch_equal(value1, value2)) {
		_set_err(ENOENT, "Value of element referenced by 'path' field did not match 'value' field");
		return -1;
	}

	return 0;
}

static int __json_patch_apply_remove(struct json_pointer_get_result *jpres)
{
	if (json_object_is_type(jpres->parent, json_type_array)) {
		return json_object_array_del_idx(jpres->parent, jpres->index_in_parent, 1);
	} else if (jpres->parent && jpres->key_in_parent) {
		json_object_object_del(jpres->parent, jpres->key_in_parent);
		return 0;
	} else {
		// We're removing the root object
		(void)json_object_put(jpres->obj);
		jpres->obj = NULL;
		return 0;
	}
}

static int json_patch_apply_remove(struct json_object **res, const char *path, struct json_patch_error *patch_error)
{
	struct json_pointer_get_result jpres;
	int rc;

	if (json_pointer_get_internal(*res, path, &jpres))
	{
		_set_err_from_ptrget(errno, "path");
		return -1;
	}

	rc = __json_patch_apply_remove(&jpres);
	if (rc < 0)
		_set_err(EINVAL, "Unable to remove path referenced by 'path' field");
	// This means we removed and freed the root object, i.e. *res
	if (jpres.parent == NULL)
		*res = NULL;
	return rc;
}

// callback for json_pointer_set_with_cb()
// key is ignored because this callback is only for arrays
static int json_object_array_insert_idx_cb(struct json_object *parent, const char *key, size_t idx,
                                           struct json_object *value, void *priv)
{
	int rc;
	int *add = priv;

	if (idx > json_object_array_length(parent))
	{
		// Note: will propagate back out through json_pointer_set_with_cb()
		errno = EINVAL;
		return -1;
	}

	if (*add)
		rc = json_object_array_insert_idx(parent, idx, value);
	else
		rc = json_object_array_put_idx(parent, idx, value);
	if (rc < 0)
		errno = EINVAL;
	return rc;
}

static int json_patch_value_is_shared(struct json_object *jso)
{
	if (jso == NULL)
		return 0;
	if (jso->_ref_count > 1)
		return 1;
	if (json_object_is_type(jso, json_type_array))
	{
		size_t ii, len = json_object_array_length(jso);
		for (ii = 0; ii < len; ii++)
		{
			if (json_patch_value_is_shared(json_object_array_get_idx(jso, ii)))
				return 1;
		}
	}
	else if (json_object_is_type(jso, json_type_object))
	{
		struct json_object_iter iter;
		json_object_object_foreachC(jso, iter)
		{
			if (json_patch_value_is_shared(iter.val))
				return 1;
		}
	}
	return 0;
}

static int json_patch_apply_add_replace(struct json_object **res,
                                        struct json_object *patch,
                                        struct json_object *patch_elem,
                                        const char *path, int add, struct json_patch_error *patch_error)
{
	struct json_object *value;
	struct json_object *value_copy = NULL;
	int rc;

	if (!json_object_object_get_ex(patch_elem, "value", &value)) {
		_set_err(EINVAL, "Patch object does not contain a 'value' field");
		return -1;
	}
	/* if this is a replace op, then we need to make sure it exists before replacing */
	if (!add && json_pointer_get(*res, path, NULL)) {
		_set_err_from_ptrget(errno, "path");
		return -1;
	}

	/* Deep copy only when patch or any subtree inside value has extra references,
	 * so single-use patches can transfer ownership without copying while shared
	 * inputs stay isolated and cannot form reference cycles. */
	if (patch->_ref_count > 1 || patch_elem->_ref_count > 1 ||
	    json_patch_value_is_shared(value))
	{
		if (value != NULL && json_object_deep_copy(value, &value_copy, NULL) < 0) {
			_set_err(ENOMEM, "Unable to copy value referenced by 'value' field");
			return -1;
		}
	}
	else
	{
		value_copy = json_object_get(value);
	}

	rc = json_pointer_set_with_cb(res, path, value_copy,
					    json_object_array_insert_idx_cb, 0, &add);
	if (rc)
	{
		_set_err(errno, "Failed to set value at path referenced by 'path' field");
		json_object_put(value_copy);
	}

	return rc;
}

// callback for json_pointer_set_with_cb()
// key is ignored because this callback is only for arrays
static int json_object_array_move_cb(struct json_object *parent, const char *key, size_t idx,
                                     struct json_object *value, void *priv)
{
	int rc;

	/**
	 * When moving within the same array, the element has already been
	 * removed, and idx refers to the shorter array (RFC 6902 section 4.4)
	 */
	if (idx > json_object_array_length(parent))
	{
		// Note: will propagate back out through json_pointer_set_with_cb()
		errno = EINVAL;
		return -1;
	}

	rc = json_object_array_insert_idx(parent, idx, value);
	if (rc < 0)
		errno = EINVAL;
	return rc;
}

static int json_patch_apply_move_copy(struct json_object **res,
                                      struct json_object *patch_elem,
                                      const char *path, int move, struct json_patch_error *patch_error)
{
	json_pointer_set_cb array_set_cb;
	void *array_set_priv;
	struct json_pointer_get_result from;
	struct json_object *jfrom;
	struct json_object *value;
	const char *from_s;
	size_t from_s_len;
	size_t path_len;
	void *from_key = NULL;
	int from_key_is_constant = 0;
	int add = 1;
	int rc;

	if (!json_object_object_get_ex(patch_elem, "from", &jfrom)) {
		_set_err(EINVAL, "Patch object does not contain a 'from' field");
		return -1;
	}

	from_s = json_object_get_type(jfrom) == json_type_string ? json_object_get_string(jfrom) : NULL;
	if (from_s == NULL) {
		_set_err(EINVAL, 
			(json_object_has_embedded_nul(jfrom)) ?
			 "Patch object has invalid 'from' field (embedded nul)" :
			 "Patch object 'from' field is not a string");
		return -1;
	}

	from_s_len = strlen(from_s);
	path_len = strlen(path);
	/**
	 * "from" is only a proper prefix of "path" when "path" is longer and
	 * the shared run of characters ends on a reference-token boundary in
	 * "path", i.e. "from" is "" or the next character in "path" is '/'.
	 * Without the boundary check, "from" being a plain string prefix of
	 * "path" (e.g. "/aa" and "/aab") was mistaken for "from" being an
	 * ancestor pointer of "path", rejecting moves between mere sibling
	 * keys that happen to share a name prefix.
	 *
	 * This only restricts "move". A "copy" is an "add" of a deep copy of
	 * the "from" value (RFC 6902 section 4.5), so copying a location into
	 * one of its children, or onto itself (which inserts a duplicate when
	 * "path" is an array index), is allowed.
	 */
	if (move && path_len > from_s_len && strncmp(from_s, path, from_s_len) == 0 &&
	    (from_s_len == 0 || path[from_s_len] == '/')) {
		/**
		 * Trying to move a parent under a child is not allowed as per
		 * RFC 6902 section 4.4:
		 *   The "from" location MUST NOT be a proper prefix of the "path"
		 *   location; i.e., a location cannot be moved into one of its children.
		 */
		_set_err(EINVAL, "Invalid attempt to move parent under a child");
		return -1;
	}

	rc = json_pointer_get_internal(*res, from_s, &from);
	if (rc)
	{
		_set_err_from_ptrget(errno, "from");
		return rc;
	}

	if (move && strcmp(from_s, path) == 0)
		return 0;

	// Note: for "move" it's impossible for json_pointer to find the root
	// obj, due to the path checks above, so from.parent is guaranteed
	// non-NULL there. "copy" may read the root, but never removes it.

	if (!move) {
		/* RFC 6902 section 4.5: "copy" duplicates the value, it does
		 * not share it.  Sharing the source via a reference (as a plain
		 * json_object_get() would) lets a later op insert the value
		 * beneath itself through a different pointer path, which the
		 * from/path string check above can't detect because both paths
		 * resolve to the same object, producing a reference cycle that
		 * loops forever on serialisation and breaks teardown.  An
		 * independent deep copy can never alias an existing node. */
		value = NULL;
		if (from.obj != NULL &&
		    json_object_deep_copy(from.obj, &value, NULL) < 0) {
			_set_err(ENOMEM, "Unable to copy value referenced by 'from' field");
			return -1;
		}
		/* copy is an "add" at the target, and json_object_array_insert_idx_cb()
		 * reads its priv as the int add flag, not as the "from" result */
		array_set_cb = json_object_array_insert_idx_cb;
		array_set_priv = &add;
	} else {
		json_object_get(from.obj);
		value = from.obj;
		/* Mark the key constant so that removing the member does not free it:
		 * it is needed to put the member back if the set below fails. */
		if (json_object_is_type(from.parent, json_type_object))
		{
			struct lh_entry *entry = lh_table_lookup_entry(
			    json_object_get_object(from.parent), from.key_in_parent);
			from_key = lh_entry_k(entry);
			from_key_is_constant = lh_entry_k_is_constant(entry);
			entry->k_is_constant = 1;
		}
		rc = __json_patch_apply_remove(&from);
		if (rc < 0) {
			json_object_put(value);
			return rc;
		}
		array_set_cb = json_object_array_move_cb;
		array_set_priv = &from;
	}

	rc = json_pointer_set_with_cb(res, path, value, array_set_cb, 0, array_set_priv);
	if (rc)
	{
		int restored = -1;

		_set_err(errno, "Failed to set value at path referenced by 'path' field");
		/* Restore the source after a failed set when allocation permits. */
		if (from_key != NULL)
		{
			struct lh_table *t = json_object_get_object(from.parent);
			restored = lh_table_insert_w_hash(
			    t, from_key, value, lh_get_hash(t, from_key),
			    from_key_is_constant ? JSON_C_OBJECT_ADD_CONSTANT_KEY : 0);
			if (restored == 0)
				from_key = NULL; /* owned by from.parent again */
		}
		else if (move)
			restored =
			    json_object_array_insert_idx(from.parent, from.index_in_parent, value);
		if (restored < 0)
			json_object_put(value);
	}
	if (!from_key_is_constant)
		free(from_key);

	return rc;
}

static int _json_patch_apply_free(struct json_object *copy_from, struct json_object *patch,
                     struct json_object **base, struct json_patch_error *patch_error)
{
	size_t ii;
	int rc = 0;
	struct json_patch_error placeholder;

	if (!patch_error)
		patch_error = &placeholder;

	patch_error->patch_failure_idx = SIZE_T_MAX;
	patch_error->errno_code = 0;

	if (base == NULL|| 
	    (*base == NULL && copy_from == NULL) ||
	    (*base != NULL && copy_from != NULL))
	{
		_set_err(EFAULT, "Exactly one of *base or copy_from must be non-NULL");
		return -1;
	}
	    
	if (!json_object_is_type(patch, json_type_array)) {
		_set_err(EFAULT, "Patch object is not of type json_type_array");
		return -1;
	}

	if (copy_from != NULL)
	{
		if (json_object_deep_copy(copy_from, base, NULL) < 0)
		{
			_set_err(ENOMEM, "Unable to copy copy_from using json_object_deep_copy()");
			return -1;
		}
	}

	/* Go through all operations ; apply them on res */
	for (ii = 0; ii < json_object_array_length(patch); ii++) {
		struct json_object *jop, *jpath;
		struct json_object *patch_elem = json_object_array_get_idx(patch, ii);
		const char *op, *path;

		patch_error->patch_failure_idx = ii;

		if (!json_object_object_get_ex(patch_elem, "op", &jop)) {
			_set_err(EINVAL, "Patch object does not contain 'op' field");
			return -1;
		}
		op = json_object_get_type(jop) == json_type_string ? json_object_get_string(jop) : NULL;
		if (op == NULL) {
			_set_err(EINVAL, 
				(json_object_has_embedded_nul(jop)) ?
				 "Patch object has invalid 'op' field (embedded nul)" :
				 "Patch object 'op' field is not a string");
			return -1;
		}
		if (!json_object_object_get_ex(patch_elem, "path", &jpath)) {
			_set_err(EINVAL, "Patch object does not contain 'path' field");
			return -1;
		}
		// Note: empty string is ok!
		path = json_object_get_type(jpath) == json_type_string ? json_object_get_string(jpath)
		                                                       : NULL;
		if (path == NULL) {
			_set_err(EINVAL, 
				(json_object_has_embedded_nul(jpath)) ?
				 "Patch object has invalid 'path' field (embedded nul)" :
				 "Patch object 'path' field is not a string");
			return -1;
		}

		if (!strcmp(op, "test"))
			rc = json_patch_apply_test(base, patch_elem, path, patch_error);
		else if (!strcmp(op, "remove"))
			rc = json_patch_apply_remove(base, path, patch_error);
		else if (!strcmp(op, "add"))
			rc = json_patch_apply_add_replace(base, patch, patch_elem, path, 1, patch_error);
		else if (!strcmp(op, "replace"))
			rc = json_patch_apply_add_replace(base, patch, patch_elem, path, 0, patch_error);
		else if (!strcmp(op, "move"))
			rc = json_patch_apply_move_copy(base, patch_elem, path, 1, patch_error);
		else if (!strcmp(op, "copy"))
			rc = json_patch_apply_move_copy(base, patch_elem, path, 0, patch_error);
		else {
			_set_err(EINVAL, "Patch object has invalid 'op' field");
			return -1;
		}
		if (rc < 0)
			break;
	}

	return rc;
}

int json_patch_apply_free(struct json_object *copy_from, struct json_object *patch,
                     struct json_object **base, struct json_patch_error *patch_error)
{
	int rc = _json_patch_apply_free(copy_from, patch, base, patch_error);
	/* Free the patch object, if it started with a _ref_count == 0 we
	   will have stolen parts of it during an "add" op so it's not
	   valid any more. */
	json_object_put(patch);
	return rc;
}


#undef json_patch_apply
/* ABI compatibility with JSON_C_0.17 */
JSON_EXPORT int json_patch_apply(struct json_object *copy_from, struct json_object *patch,
                     struct json_object **base, struct json_patch_error *patch_error);
JSON_EXPORT int json_patch_apply(struct json_object *copy_from, struct json_object *patch,
                     struct json_object **base, struct json_patch_error *patch_error)
{
	return json_patch_apply_nofree(copy_from, patch, base, patch_error);
}
