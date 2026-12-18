/*
 * Copyright (c) 2016 Alexandru Ardelean.
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the MIT license. See COPYING for details.
 *
 */

#include "config.h"

#include "strerror_override.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json_object_private.h"
#include "json_pointer.h"
#include "json_pointer_private.h"
#include "linkhash.h"
#include "strdup_compat.h"
#include "vasprintf_compat.h"

/* Avoid ctype.h and locale overhead */
#define is_plain_digit(c) ((c) >= '0' && (c) <= '9')

/**
 * JavaScript Object Notation (JSON) Pointer
 *   RFC 6901 - https://tools.ietf.org/html/rfc6901
 */

static void string_replace_all_occurrences_with_char(char *s, const char *occur, char repl_char)
{
	size_t slen = strlen(s);
	size_t skip = strlen(occur) - 1; /* length of the occurrence, minus the char we're replacing */
	char *p = s;
	while ((p = strstr(p, occur)))
	{
		*p = repl_char;
		p++;
		slen -= skip;
		memmove(p, (p + skip), slen - (p - s) + 1); /* includes null char too */
	}
}

static int is_valid_index(const char *path, size_t *idx)
{
	size_t i, len = strlen(path);
	unsigned long long ull;
	/* an empty reference token is never a valid array index */
	if (len == 0)
	{
		errno = EINVAL;
		return 0;
	}
	/* this code-path optimizes a bit, for when we reference the 0-9 index range
	 * in a JSON array and because leading zeros not allowed
	 */
	if (len == 1)
	{
		if (is_plain_digit(path[0]))
		{
			*idx = (path[0] - '0');
			return 1;
		}
		errno = EINVAL;
		return 0;
	}
	/* leading zeros not allowed per RFC */
	if (path[0] == '0')
	{
		errno = EINVAL;
		return 0;
	}
	/* RFC states base-10 decimals */
	for (i = 0; i < len; i++)
	{
		if (!is_plain_digit(path[i]))
		{
			errno = EINVAL;
			return 0;
		}
	}

	// We know it's all digits, so the only error case here is overflow,
	// but ULLONG_MAX will be longer than any array length so that's ok.
	// Where size_t is narrower than that (32-bit targets) the conversion
	// would wrap e.g. "4294967296" around to 0, so saturate instead.
	ull = strtoull(path, NULL, 10);
	*idx = (size_t)ull;
	if ((unsigned long long)*idx != ull)
		*idx = (size_t)-1;

	return 1;
}

static int json_pointer_get_single_path(struct json_object *obj, char *path,
                                        struct json_object **value, size_t *idx)
{
	if (json_object_is_type(obj, json_type_array))
	{
		if (!is_valid_index(path, idx))
			return -1;
		if (*idx >= json_object_array_length(obj))
		{
			errno = ENOENT;
			return -1;
		}

		/* A null element is stored as NULL, but it exists */
		if (value)
			*value = json_object_array_get_idx(obj, *idx);
		return 0;
	}

	/* RFC states that we first must eval all ~1 then all ~0 */
	string_replace_all_occurrences_with_char(path, "~1", '/');
	string_replace_all_occurrences_with_char(path, "~0", '~');

	if (!json_object_object_get_ex(obj, path, value))
	{
		errno = ENOENT;
		return -1;
	}

	return 0;
}

static int json_pointer_set_single_path(struct json_object *parent, const char *path,
                                        struct json_object *value,
					json_pointer_set_cb set_cb, int cb_handles_obj, void *priv)
{
	if (json_object_is_type(parent, json_type_array))
	{
		size_t idx;
		/* RFC (Chapter 4) states that '-' may be used to add new elements to an array */
		if (path[0] == '-' && path[1] == '\0')
			return json_object_array_add(parent, value);
		if (!is_valid_index(path, &idx))
			return -1;
		return set_cb(parent, NULL, idx, value, priv);
	}

	if (json_object_is_type(parent, json_type_object))
	{
		/* Unlike the getter, which decodes the reference token in
		 * json_pointer_get_single_path(), nothing had decoded the '~1'/'~0'
		 * escapes on the way here, so a member whose name contains '/' or '~'
		 * was addressed under its still-escaped spelling. Decode a copy per
		 * RFC 6901 (first '~1' then '~0') before using it as the key.
		 */
		char *key = strdup(path);
		int rc;

		if (key == NULL)
			return -1;
		string_replace_all_occurrences_with_char(key, "~1", '/');
		string_replace_all_occurrences_with_char(key, "~0", '~');

		if (cb_handles_obj)
			rc = set_cb(parent, key, (size_t)-1, value, priv);
		else
			rc = json_object_object_add(parent, key, value);
		free(key);
		return rc;
	}

	/* Getting here means that we tried to "dereference" a primitive JSON type
	 * (like string, int, bool).i.e. add a sub-object to it
	 */
	errno = ENOENT;
	return -1;
}

static int json_pointer_result_get_recursive(struct json_object *obj, char *path,
                                             struct json_pointer_get_result *res)
{
	struct json_object *parent_obj = obj;
	size_t idx = 0;
	char *endp;
	int rc;

	/* All paths (on each recursion level must have a leading '/' */
	if (path[0] != '/')
	{
		errno = EINVAL;
		return -1;
	}
	path++;

	endp = strchr(path, '/');
	if (endp)
		*endp = '\0';

	/* If we err-ed here, return here */
	if ((rc = json_pointer_get_single_path(obj, path, &obj, &idx)))
		return rc;

	if (endp)
	{
		/* Put the slash back, so that the sanity check passes on next recursion level */
		*endp = '/';
		return json_pointer_result_get_recursive(obj, endp, res);
	}

	/* We should be at the end of the recursion here */
	if (res) {
		res->parent = parent_obj;
		res->obj = obj;
		if (json_object_is_type(res->parent, json_type_array))
			res->index_in_parent = idx;
		else
			res->key_in_parent = path;
	}

	return 0;
}

static int json_pointer_object_get_recursive(struct json_object *obj, char *path,
                                             struct json_object **value)
{
	struct json_pointer_get_result res;
	int rc;

	rc = json_pointer_result_get_recursive(obj, path, &res);
	if (rc)
		return rc;

	if (value)
		*value = res.obj;

	return 0;
}

int json_pointer_get_internal(struct json_object *obj, const char *path,
                              struct json_pointer_get_result *res)
{
	char *path_copy = NULL;
	int rc;

	if (!obj || !path)
	{
		errno = EINVAL;
		return -1;
	}

	if (path[0] == '\0')
	{
		res->parent = NULL;
		res->obj = obj;
		res->key_in_parent = NULL;
		res->index_in_parent = UINT32_MAX;
		return 0;
	}

	/* pass a working copy to the recursive call */
	if (!(path_copy = strdup(path)))
	{
		errno = ENOMEM;
		return -1;
	}
	rc = json_pointer_result_get_recursive(obj, path_copy, res);
	/* key_in_parent points at the decoded reference token in path_copy,
	 * which is freed below.  The same offset in the caller's path is still
	 * escaped ("a~1b" rather than "a/b"), so use the key as it is stored in
	 * the parent object instead.
	 */
	if (rc == 0 && json_object_is_type(res->parent, json_type_object) && res->key_in_parent)
	{
		struct lh_entry *entry =
		    lh_table_lookup_entry(json_object_get_object(res->parent), res->key_in_parent);
		res->key_in_parent = entry ? (const char *)lh_entry_k(entry) : NULL;
	}
	free(path_copy);

	return rc;
}

int json_pointer_get(struct json_object *obj, const char *path, struct json_object **res)
{
	struct json_pointer_get_result jpres;
	int rc;

	rc = json_pointer_get_internal(obj, path, &jpres);
	if (rc)
		return rc;

	if (res)
		*res = jpres.obj;

	return 0;
}

int json_pointer_getf(struct json_object *obj, struct json_object **res, const char *path_fmt, ...)
{
	char *path_copy = NULL;
	int rc = 0;
	va_list args;

	if (!obj || !path_fmt)
	{
		errno = EINVAL;
		return -1;
	}

	va_start(args, path_fmt);
	rc = vasprintf(&path_copy, path_fmt, args);
	va_end(args);

	if (rc < 0)
		return rc;

	if (path_copy[0] == '\0')
	{
		if (res)
			*res = obj;
		goto out;
	}

	rc = json_pointer_object_get_recursive(obj, path_copy, res);
out:
	free(path_copy);

	return rc;
}

int json_pointer_set_with_cb(struct json_object **obj, const char *path,
				   struct json_object *value,
				   json_pointer_set_cb set_cb, int cb_handles_obj, void *priv)
{
	const char *endp;
	char *path_copy = NULL;
	struct json_object *set = NULL;
	int rc;

	if (!obj || !path)
	{
		errno = EINVAL;
		return -1;
	}

	if (path[0] == '\0')
	{
		if (value != *obj)
			json_object_put(*obj);
		else /* replacing the document with itself keeps it in place */
			_json_object_put_self_alias(value);
		*obj = value;
		return 0;
	}

	if (path[0] != '/')
	{
		errno = EINVAL;
		return -1;
	}

	/* If there's only 1 level to set, stop here */
	if ((endp = strrchr(path, '/')) == path)
	{
		path++;
		return json_pointer_set_single_path(*obj, path, value, set_cb, cb_handles_obj, priv);
	}

	/* pass a working copy to the recursive call */
	if (!(path_copy = strdup(path)))
	{
		errno = ENOMEM;
		return -1;
	}
	path_copy[endp - path] = '\0';
	rc = json_pointer_object_get_recursive(*obj, path_copy, &set);
	free(path_copy);

	if (rc)
		return rc;

	endp++;
	return json_pointer_set_single_path(set, endp, value, set_cb, cb_handles_obj, priv);
}

static int default_put_cb(struct json_object *parent, const char *key, size_t idx,
                          struct json_object *value, void *priv)
{
    if (key == NULL)
        return json_object_array_put_idx(parent, idx, value);
    else
        return json_object_object_add(parent, key, value);
}

int json_pointer_set(struct json_object **obj, const char *path, struct json_object *value)
{
	return json_pointer_set_with_cb(obj, path, value, default_put_cb, 1, NULL);
}

int json_pointer_setf(struct json_object **obj, struct json_object *value, const char *path_fmt,
                      ...)
{
	char *endp;
	char *path_copy = NULL;
	struct json_object *set = NULL;
	va_list args;
	int rc = 0;

	if (!obj || !path_fmt)
	{
		errno = EINVAL;
		return -1;
	}

	/* pass a working copy to the recursive call */
	va_start(args, path_fmt);
	rc = vasprintf(&path_copy, path_fmt, args);
	va_end(args);

	if (rc < 0)
		return rc;

	if (path_copy[0] == '\0')
	{
		rc = 0;
		if (value != *obj)
			json_object_put(*obj);
		else /* replacing the document with itself keeps it in place */
			_json_object_put_self_alias(value);
		*obj = value;
		goto out;
	}

	if (path_copy[0] != '/')
	{
		errno = EINVAL;
		rc = -1;
		goto out;
	}

	/* If there's only 1 level to set, stop here */
	if ((endp = strrchr(path_copy, '/')) == path_copy)
	{
		set = *obj;
		goto set_single_path;
	}

	*endp = '\0';
	rc = json_pointer_object_get_recursive(*obj, path_copy, &set);

	if (rc)
		goto out;

set_single_path:
	endp++;
	rc = json_pointer_set_single_path(set, endp, value, default_put_cb, 1, NULL);
out:
	free(path_copy);
	return rc;
}

int json_pointer_set_with_limit_index(struct json_object **obj, const char *path,
                                    struct json_object *value, size_t limit_index)
{
	// -1 means no limits
    if (limit_index == (size_t)-1)
    {
        return json_pointer_set_with_cb(obj, path, value, default_put_cb, 1, NULL);
    }
    return json_pointer_set_with_cb(obj, path, value,
                      json_object_array_put_with_idx_limit_cb, 0, &limit_index);
}

/* safe callback for array index limit */
int json_object_array_put_with_idx_limit_cb(struct json_object *jso, const char *key, size_t idx,
                                    		struct json_object *jso_new, void *priv)
{
	size_t max_idx;

	if (key == NULL)
	{
		// array operation
    	// use priv as a size_t pointer to pass in the maximum allowed index.
		// The priv is required context for this callback and must not be NULL.
		if (!priv)
		{
			errno = EFAULT;
			return -1;
		}

    	max_idx = *(size_t*)priv;

    	// Check against a maximum to prevent excessive memory allocations.
		// An extremely large index, even if it doesn't overflow size_t,
		// will cause a huge memory allocation request via realloc,
		// leading to an OOM.
		if (idx > max_idx)
    	{
        	errno = EINVAL;
        	return -1;
    	}
    	return json_object_array_put_idx(jso, idx, jso_new);
	}
	else
	{
		// object operation
        return json_object_object_add(jso, key, jso_new);
	}
}
