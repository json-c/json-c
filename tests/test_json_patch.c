#ifdef NDEBUG
#undef NDEBUG
#endif
#include "strerror_override.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "config.h"
#include "unistd_compat.h"
#include "snprintf_compat.h"

#include "json.h"

#ifndef PATH_MAX
#define PATH_MAX 256
#endif

/* printf("%s", NULL) prints emptry string on AIX.
 * Use this macro to guard all printf %s args that may be NULL*/
#define STR_OR_NULL(s) ((s) ? (s) : "(null)")


int test_json_patch_op(struct json_object *jo)
{
	const char *comment = json_object_get_string(json_object_object_get(jo, "comment"));
	struct json_object *doc = json_object_object_get(jo, "doc");
	struct json_object *patch = json_object_object_get(jo, "patch");
	struct json_object *expected = NULL;
	json_bool have_expected = json_object_object_get_ex(jo, "expected", &expected);
	struct json_object *error = json_object_object_get(jo, "error");
	const char *error_s = json_object_get_string(error);
	struct json_object *res = NULL;
	int test_result = 0;

	printf("Testing '%s', doc '%s' patch '%s' : ",
                STR_OR_NULL(comment ? comment : error_s),
		json_object_get_string(doc),
		json_object_get_string(patch));
	if (!error && !have_expected) {
		printf("BAD TEST - no expected or error conditions in test: %s\n", json_object_to_json_string(jo));
		return 1;
	}
	fflush(stdout);
	struct json_patch_error jperr;
	json_object_get(patch);
	json_object_object_del(jo, "patch"); // json_patch_apply_free will free it
	if (error) {
		assert(-1 == json_patch_apply_free(doc, patch, &res, &jperr));
		assert(jperr.errno_code != 0);
		if (error_s == NULL || strcmp(jperr.errmsg, error_s) != 0) {
			printf("FAIL: wrong error [%s] but expected [%s]\n", jperr.errmsg, error_s);
			test_result = 1;
		}
		else
		{
			printf("OK\n");
			printf(" => json_patch_apply failed as expected: %s at patch idx %zu: %s\n",
				strerror(jperr.errno_code), jperr.patch_failure_idx, jperr.errmsg);
		}
	} else {
		int ret;
		ret = json_patch_apply_free(doc, patch, &res, &jperr);
		if (ret) {
			fprintf(stderr, "FAIL: json_patch_apply() returned '%d'\n", ret);
			fprintf(stderr, "Expected: %s\n", json_object_get_string(expected));
			fprintf(stderr, "Got: %s\n", res ? json_object_get_string(res) : "(null)");
			fprintf(stderr, "json_patch_apply failed: %s at patch idx %zu: %s\n",
				strerror(jperr.errno_code), jperr.patch_failure_idx, jperr.errmsg);
			test_result = 1;
		} else {
			// Note: res might be NULL if the whole document was removed
			assert(jperr.errno_code == 0);
			ret = json_object_equal(expected, res);
			if (ret == 0) {
				fprintf(stderr, "FAIL: json_object_equal() returned '%d'\n", ret);
				fprintf(stderr, "Expected: %s\n", json_object_get_string(expected));
				fprintf(stderr, "Got: %s\n", json_object_get_string(res));
				test_result = 1;
			}
			else {
				printf("OK\n");
			}
		}
	}
	json_object_put(res);
	return test_result;
}

int test_json_patch_using_file(const char *testdir, const char *filename)
{
	char full_filename[PATH_MAX];
	if (testdir)
		(void)snprintf(full_filename, sizeof(full_filename), "%s/%s", testdir, filename);
	else
		(void)snprintf(full_filename, sizeof(full_filename), "%s", filename);
	size_t ii;
	int test_result = 0;

	printf("Testing using file %s\n", filename);
	int fd = open(full_filename, O_RDONLY);
	if (fd < 0)
	{
		fprintf(stderr, "FAIL: unable to open %s: %s\n", full_filename, strerror(errno));
		return 1;
	}
	json_tokener *tok = json_tokener_new();
	json_tokener_set_flags(tok, JSON_TOKENER_ALLOW_EMBEDDED_NUL);
	json_object *jo = json_tokener_parse_from_fd(tok, fd, NULL);
	if (!jo) {
		fprintf(stderr, "FAIL: unable to open and parse %s: %s\n", full_filename, strerror(errno));
		fprintf(stderr, "json_util_get_last_err()=%s\n", json_util_get_last_err());
		return 1;
	}

	json_object *extra = json_tokener_parse_from_fd(tok, fd, NULL);
	enum json_tokener_error jerr = json_tokener_get_error(tok);
	if (jerr == json_tokener_success)
	{
		fprintf(stderr, "FAIL: extra object read from %s: %s\n", full_filename, json_object_to_json_string(extra));
		json_object_put(extra);
		json_object_put(jo);
		return 1;
	}
	if (jerr != json_tokener_eof)
	{
		fprintf(stderr, "FAIL: got error after first object in %s: %s\n", full_filename, json_tokener_error_desc(jerr));
		json_object_put(jo);
		return 1;
	}
	json_tokener_free(tok);

	for (ii = 0; ii < json_object_array_length(jo); ii++) {
		struct json_object *jo1 = json_object_array_get_idx(jo, ii);
		if (test_json_patch_op(jo1) != 0)
		{
			fflush(stdout);
			fflush(stderr);
			test_result = 1;
		}
	}

	json_object_put(jo);
	return test_result;
}

static void note_freed(struct json_object *jso, void *userdata)
{
	(void)jso;
	++*(int *)userdata;
}

/* A failed move keeps the moved value in the document: it is not freed, and
 * an object member is put back at the end of its object.
 */
static const struct failed_move
{
	const char *label;
	const char *doc;
	const char *patch;
	const char *from;
	const char *expected;
} failed_moves[] = {
    {"failed move of an object member to an array index out of range",
     "{\"x\":{\"k\":1},\"arr\":[1,2]}", "[{\"op\":\"move\",\"from\":\"/x\",\"path\":\"/arr/9\"}]",
     "/x", "{\"arr\":[1,2],\"x\":{\"k\":1}}"},
    {"failed move of an object member to a missing parent", "{\"x\":{\"k\":1},\"arr\":[1,2]}",
     "[{\"op\":\"move\",\"from\":\"/x\",\"path\":\"/nope/y\"}]", "/x",
     "{\"arr\":[1,2],\"x\":{\"k\":1}}"},
    {"failed move of an array element puts it back at its index", "{\"arr\":[1,2,3]}",
     "[{\"op\":\"move\",\"from\":\"/arr/1\",\"path\":\"/arr/9\"}]", "/arr/1", "{\"arr\":[1,2,3]}"},
    {"failed move with a raw ~ in from keeps the member", "{\"~\":{\"b\":{\"k\":1}},\"z\":2}",
     "[{\"op\":\"move\",\"from\":\"/~\",\"path\":\"/~0/b/x\"}]", "/~",
     "{\"z\":2,\"~\":{\"b\":{\"k\":1}}}"},
};

static void test_failed_move_keeps_document(const struct failed_move *t)
{
	struct json_object *base = json_tokener_parse(t->doc);
	struct json_object *patch = json_tokener_parse(t->patch);
	struct json_object *src = NULL;
	struct json_patch_error jperr;
	int freed = 0;
	const char *after;
	int rc;

	assert(base != NULL && patch != NULL);
	assert(json_pointer_get(base, t->from, &src) == 0);
	json_object_set_userdata(src, &freed, note_freed);

	rc = json_patch_apply_free(NULL, patch, &base, &jperr);
	assert(rc == -1);
	assert(jperr.errno_code != 0);
	assert(strcmp(jperr.errmsg, "Failed to set value at path referenced by 'path' field") == 0);
	after = json_object_to_json_string_ext(base, JSON_C_TO_STRING_PLAIN);
	if (strcmp(after, t->expected) != 0)
		fprintf(stderr, "FAIL: %s: document is %s, expected %s\n", t->label, after,
		        t->expected);
	assert(strcmp(after, t->expected) == 0);
	assert(freed == 0);

	json_object_put(base);
	assert(freed == 1);
	printf("Testing %s : OK\n", t->label);
}

int main(int argc, char **argv)
{
	const char *testdir;
	int exitcode = 0;
	if (argc < 2)
	{
		fprintf(stderr,
			"Usage: %s <testdir>|<testfile>\n"
			"  <testdir>  - the location of input files:\n"
                        "     json_patch_spec_tests.json\n"
                        "     json_patch_tests.json\n"
                        "  <testfile> - a specific input file to use\n",
			argv[0]);
		return EXIT_FAILURE;
	}
	testdir = argv[1];

	//      Test json_c_version.c
	if (strncmp(json_c_version(), JSON_C_VERSION, sizeof(JSON_C_VERSION)))
	{
		printf("FAIL: Output from json_c_version(): %s does not match %s",
		       json_c_version(), JSON_C_VERSION);
		return EXIT_FAILURE;
	}
	if (json_c_version_num() != JSON_C_VERSION_NUM)
	{
		printf("FAIL: Output from json_c_version_num(): %d does not match %d",
		       json_c_version_num(), JSON_C_VERSION_NUM);
		return EXIT_FAILURE;
	}

	struct stat st;
	if (stat(testdir, &st) < 0)
	{
		printf("FAIL: unable to stat %s: %s\n", testdir, strerror(errno));
		return EXIT_FAILURE;
	}
	if ((st.st_mode & S_IFMT) == S_IFDIR)
	{
		exitcode = exitcode | test_json_patch_using_file(testdir, "json_patch_spec_tests.json");
		exitcode = exitcode | test_json_patch_using_file(testdir, "json_patch_tests.json");
	}
	else
	{
		const char *testfile = testdir;
		exitcode = exitcode | test_json_patch_using_file(NULL, testfile);
	}

	/* add and replace must deep copy "value" when patch or its children have
	 * extra references, while transferring ownership directly for single-use
	 * json_patch_apply_free() calls. */
	{
		struct json_object *doc = json_tokener_parse("{\"r\":0}");
		struct json_object *patch = json_tokener_parse(
		    "[{\"op\":\"add\",\"path\":\"/a\",\"value\":{\"k\":1}},"
		    " {\"op\":\"replace\",\"path\":\"/a/k\",\"value\":99},"
		    " {\"op\":\"replace\",\"path\":\"/r\",\"value\":{\"m\":2}},"
		    " {\"op\":\"add\",\"path\":\"/r/n\",\"value\":3}]");
		struct json_object *res = NULL;
		struct json_patch_error jperr;
		assert(json_patch_apply(doc, patch, &res, &jperr) == 0);
		assert(json_object_get_int(json_object_object_get(
		           json_object_object_get(json_object_array_get_idx(patch, 0), "value"),
		           "k")) == 1);
		assert(json_object_object_get(
		           json_object_object_get(json_object_array_get_idx(patch, 2), "value"),
		           "n") == NULL);
		assert(json_object_get_int(json_object_object_get(
		           json_object_object_get(res, "a"), "k")) == 99);
		assert(json_object_get_int(json_object_object_get(
		           json_object_object_get(res, "r"), "n")) == 3);
		json_object_put(res);
		json_object_put(patch);
		json_object_put(doc);
		printf("Testing add and replace deep copy isolation : OK\n");
	}
	{
		struct json_object *doc = json_tokener_parse("{}");
		struct json_object *patch = json_tokener_parse(
		    "[{\"op\":\"add\",\"path\":\"/a\",\"value\":{\"k\":1}}]");
		struct json_object *expected_val =
		    json_object_object_get(json_object_array_get_idx(patch, 0), "value");
		struct json_object *res = NULL;
		struct json_patch_error jperr;
		assert(json_patch_apply_free(doc, patch, &res, &jperr) == 0);
		assert(json_object_object_get(res, "a") == expected_val);
		assert(json_object_get_int(json_object_object_get(
		           json_object_object_get(res, "a"), "k")) == 1);
		json_object_put(res);
		json_object_put(doc);
		printf("Testing single-use json_patch_apply_free ownership transfer : OK\n");
	}
	{
		struct json_object *doc = json_tokener_parse("{}");
		struct json_object *shared = json_object_new_object();
		struct json_object *patch = json_tokener_parse(
		    "[{\"op\":\"add\",\"path\":\"/a\",\"value\":null},"
		    " {\"op\":\"add\",\"path\":\"/a/self\",\"value\":null}]");
		json_object_object_add(json_object_array_get_idx(patch, 0), "value",
		                       json_object_get(shared));
		json_object_object_add(json_object_array_get_idx(patch, 1), "value", shared);
		struct json_object *res = NULL;
		struct json_patch_error jperr;
		assert(json_patch_apply_free(doc, patch, &res, &jperr) == 0);
		assert(json_object_to_json_string(res) != NULL);
		json_object_put(res);
		json_object_put(doc);
		printf("Testing add shared value cycle prevention : OK\n");
	}
	{
		struct json_object *doc = json_tokener_parse("{}");
		struct json_object *shared = json_object_new_object();
		struct json_object *w1 = json_object_new_object();
		struct json_object *w2 = json_object_new_object();
		struct json_object *patch = json_tokener_parse(
		    "[{\"op\":\"add\",\"path\":\"/a\",\"value\":null},"
		    " {\"op\":\"add\",\"path\":\"/a/w/self\",\"value\":null}]");
		json_object_object_add(w1, "w", json_object_get(shared));
		json_object_object_add(w2, "w2", shared);
		json_object_object_add(json_object_array_get_idx(patch, 0), "value", w1);
		json_object_object_add(json_object_array_get_idx(patch, 1), "value", w2);
		struct json_object *res = NULL;
		struct json_patch_error jperr;
		assert(json_patch_apply_free(doc, patch, &res, &jperr) == 0);
		assert(json_object_to_json_string(res) != NULL);
		json_object_put(res);
		json_object_put(doc);
		printf("Testing add nested shared value cycle prevention : OK\n");
	}
	{
		size_t ii;
		for (ii = 0; ii < sizeof(failed_moves) / sizeof(failed_moves[0]); ii++)
			test_failed_move_keeps_document(&failed_moves[ii]);
	}
	return exitcode;
}
