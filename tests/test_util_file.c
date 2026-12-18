#ifdef NDEBUG
#undef NDEBUG
#endif
#include "strerror_override.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
#endif /* defined(_WIN32) */
#include <fcntl.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if HAVE_UNISTD_H
#include <unistd.h>
#endif /* HAVE_UNISTD_H */
#include <assert.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "json.h"
#include "json_util.h"
#include "snprintf_compat.h"

static void test_read_valid_with_fd(const char *testdir);
static void test_read_valid_nested_with_fd(const char *testdir);
static void test_read_eof_scalars(void);
static void test_read_chunk_boundaries(void);
static void test_read_long_decimal(void);
static void test_read_nonexistant(void);
#ifndef _WIN32
static void test_read_closed(void);
static void test_read_error_after_result(void);
#endif

static void test_write_to_file(void);
static void stat_and_cat(const char *file);
static void test_read_fd_equal(const char *testdir);

#ifndef PATH_MAX
#define PATH_MAX 256
#endif

static void test_write_to_file(void)
{
	json_object *jso;

	jso = json_tokener_parse("{"
	                         "\"foo\":1234,"
	                         "\"foo1\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo2\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo3\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo4\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo5\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo6\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo7\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo8\":\"abcdefghijklmnopqrstuvwxyz\","
	                         "\"foo9\":\"abcdefghijklmnopqrstuvwxyz\""
	                         "}");
	const char *outfile = "json.out";
	int rv = json_object_to_file(outfile, jso);
	printf("%s: json_object_to_file(%s, jso)=%d\n", (rv == 0) ? "OK" : "FAIL", outfile, rv);
	if (rv == 0)
		stat_and_cat(outfile);

	putchar('\n');

	const char *outfile2 = "json2.out";
	rv = json_object_to_file_ext(outfile2, jso, JSON_C_TO_STRING_PRETTY);
	printf("%s: json_object_to_file_ext(%s, jso, JSON_C_TO_STRING_PRETTY)=%d\n",
	       (rv == 0) ? "OK" : "FAIL", outfile2, rv);
	if (rv == 0)
		stat_and_cat(outfile2);

	const char *outfile3 = "json3.out";
	int d = open(outfile3, O_WRONLY | O_CREAT, 0600);
	if (d < 0)
	{
		printf("FAIL: unable to open %s %s\n", outfile3, strerror(errno));
		return;
	}
	rv = json_object_to_fd(d, jso, JSON_C_TO_STRING_PRETTY);
	printf("%s: json_object_to_fd(%s, jso, JSON_C_TO_STRING_PRETTY)=%d\n",
	       (rv == 0) ? "OK" : "FAIL", outfile3, rv);
	// Write the same object twice
	rv = json_object_to_fd(d, jso, JSON_C_TO_STRING_PLAIN);
	printf("%s: json_object_to_fd(%s, jso, JSON_C_TO_STRING_PLAIN)=%d\n",
	       (rv == 0) ? "OK" : "FAIL", outfile3, rv);
	close(d);
	if (rv == 0)
		stat_and_cat(outfile3);

	json_object_put(jso);
}

static void stat_and_cat(const char *file)
{
	struct stat sb;
	int flags = O_RDONLY;
#ifdef O_BINARY
	// This fixes Windows which otherwise opens this in text mode and returns different counts
	flags |= O_BINARY;
#endif
	int d = open(file, flags);
	if (d < 0)
	{
		printf("FAIL: unable to open %s: %s\n", file, strerror(errno));
		return;
	}
	if (fstat(d, &sb) < 0)
	{
		printf("FAIL: unable to stat %s: %s\n", file, strerror(errno));
		close(d);
		return;
	}
	char *buf = malloc(sb.st_size + 1);
	if (!buf)
	{
		printf("FAIL: unable to allocate memory\n");
		close(d);
		return;
	}
	if (read(d, buf, sb.st_size) < sb.st_size)
	{
		printf("FAIL: unable to read all of %s: %s\n", file, strerror(errno));
		free(buf);
		close(d);
		return;
	}
	buf[sb.st_size] = '\0';
	printf("file[%s], size=%d, contents=%s\n", file, (int)sb.st_size, buf);
	free(buf);
	close(d);
}

int main(int argc, char **argv)
{
	//	json_object_to_file(file, obj);
	//	json_object_to_file_ext(file, obj, flags);

	const char *testdir;
	if (argc < 2)
	{
		fprintf(stderr,
		        "Usage: %s <testdir>\n"
		        "  <testdir> is the location of input files\n",
		        argv[0]);
		return EXIT_FAILURE;
	}
	testdir = argv[1];

	//	Test json_c_version.c
	if (strncmp(json_c_version(), JSON_C_VERSION, sizeof(JSON_C_VERSION)))
	{
		printf("FAIL: Output from json_c_version(): %s "
		       "does not match %s",
		       json_c_version(), JSON_C_VERSION);
		return EXIT_FAILURE;
	}
	if (json_c_version_num() != JSON_C_VERSION_NUM)
	{
		printf("FAIL: Output from json_c_version_num(): %d "
		       "does not match %d",
		       json_c_version_num(), JSON_C_VERSION_NUM);
		return EXIT_FAILURE;
	}

	test_read_valid_with_fd(testdir);
	test_read_valid_nested_with_fd(testdir);
	test_read_eof_scalars();
	test_read_chunk_boundaries();
	test_read_long_decimal();
	test_read_nonexistant();
	#ifndef _WIN32
	// Disabled because the Windows CRT causes a crash during this test that cannot be disabled/stopped/worked around
	test_read_closed();
	test_read_error_after_result();
	#endif
	test_write_to_file();
	test_read_fd_equal(testdir);
	return EXIT_SUCCESS;
}

static void test_read_eof_scalars(void)
{
	const char *values[] = {"123", "true"};
	const char *filename = "eof-scalar.json";
	size_t i;

	for (i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		int d = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		json_object *jso;
		assert(d >= 0);
		assert(write(d, values[i], strlen(values[i])) == (ssize_t)strlen(values[i]));
		assert(close(d) == 0);

		jso = json_object_from_file(filename);
		assert(jso != NULL);
		assert(strcmp(json_object_to_json_string_ext(jso, JSON_C_TO_STRING_PLAIN), values[i]) == 0);
		json_object_put(jso);
	}
}

/* Compare file parsing with a single, EOF-terminated tokener call. */
static void test_read_chunk_boundaries(void)
{
	const char *values[] = {"1234e-7", "true", "null", "[1,2]", "\"a\\u1234b\"",
	                        "{} /bad", "true /* trailing", "[] /*good*/ extra", "[false", "-Infinity", "{\"key\":\"\\ud83d\\ude03\"}", "{} //comment"};
	char input[2 * JSON_FILE_BUF_SIZE];
	size_t i, j;

	for (i = 0; i < sizeof(values) / sizeof(*values); i++)
	{
		size_t n = strlen(values[i]);
		for (j = 0; j <= n; j++)
		{
			const size_t prefix = JSON_FILE_BUF_SIZE - j;
			struct json_tokener *tok = json_tokener_new();
			json_object *expected, *actual;
			char byte;
			int fd = open("chunked.json", O_RDWR | O_CREAT | O_TRUNC, 0600);
			assert(fd >= 0 && tok != NULL);
			memset(input, ' ', prefix);
			memcpy(input + prefix, values[i], n + 1);
			expected = json_tokener_parse_ex(tok, input, (int)(prefix + n + 1));
			assert(write(fd, input, prefix + n) == (int)(prefix + n));
			/* The fd must be drained even after success or a syntax error. */
			if (!strcmp(values[i], "{} /bad") || !strcmp(values[i], "[] /*good*/ extra"))
			{
				memset(input, ' ', sizeof(input));
				assert(write(fd, input, sizeof(input)) == (int)sizeof(input));
			}
			assert(lseek(fd, 0, SEEK_SET) == 0);
			actual = json_object_from_fd(fd);
			assert(json_object_equal(expected, actual));
			if (!actual)
			{
				const char *reason = json_tokener_error_desc(json_tokener_get_error(tok));
				assert(strstr(json_util_get_last_err(), reason) != NULL);
			}
			assert(read(fd, &byte, 1) == 0);
			assert(close(fd) == 0);
			json_object_put(expected);
			json_object_put(actual);
			json_tokener_free(tok);
		}
	}
}

/* Preserve the source spelling of a decimal that spans several reads. */
static void test_read_long_decimal(void)
{
	char input[3 * JSON_FILE_BUF_SIZE + 8];
	size_t len = sizeof(input) - 1;
	int fd = open("chunked.json", O_RDWR | O_CREAT | O_TRUNC, 0600);
	json_object *obj;

	assert(fd >= 0);
	memset(input, '2', len);
	input[0] = '1';
	input[1] = '.';
	memcpy(input + 3 * JSON_FILE_BUF_SIZE - 1, "E-000002", 8);
	input[len] = '\0';
	assert(write(fd, input, len) == (int)len);
	assert(lseek(fd, 0, SEEK_SET) == 0);
	obj = json_object_from_fd(fd);
	assert(obj != NULL);
	assert(strcmp(json_object_to_json_string_ext(obj, JSON_C_TO_STRING_PLAIN), input) == 0);
	json_object_put(obj);
	assert(close(fd) == 0);
}

static void test_read_valid_with_fd(const char *testdir)
{
	char filename[PATH_MAX];
	(void)snprintf(filename, sizeof(filename), "%s/valid.json", testdir);
	int flags = O_RDONLY;
#ifdef O_BINARY
	// This fixes Windows which otherwise opens this in text mode and returns different counts
	flags |= O_BINARY;
#endif
	int d = open(filename, flags);
	if (d < 0)
	{
		fprintf(stderr, "FAIL: unable to open %s: %s\n", filename, strerror(errno));
		exit(EXIT_FAILURE);
	}
	json_object *jso = json_object_from_fd(d);
	if (jso != NULL)
	{
		printf("OK: json_object_from_fd(valid.json)=%s\n", json_object_to_json_string(jso));
		json_object_put(jso);
	}
	else
	{
		fprintf(stderr, "FAIL: unable to parse contents of %s: %s\n", filename,
		        json_util_get_last_err());
	}
	close(d);
}

static void test_read_valid_nested_with_fd(const char *testdir)
{
	char filename[PATH_MAX];
	(void)snprintf(filename, sizeof(filename), "%s/valid_nested.json", testdir);
	int flags = O_RDONLY;
#ifdef O_BINARY
	// This fixes Windows which otherwise opens this in text mode and returns different counts
	flags |= O_BINARY;
#endif
	int d = open(filename, flags);
	if (d < 0)
	{
		fprintf(stderr, "FAIL: unable to open %s: %s\n", filename, strerror(errno));
		exit(EXIT_FAILURE);
	}
	assert(NULL == json_object_from_fd_ex(d, -2));
	json_object *jso = json_object_from_fd_ex(d, 20);
	if (jso != NULL)
	{
		printf("OK: json_object_from_fd_ex(valid_nested.json, 20)=%s\n",
		       json_object_to_json_string(jso));
		json_object_put(jso);
	}
	else
	{
		fprintf(stderr, "FAIL: unable to parse contents of %s: %s\n", filename,
		        json_util_get_last_err());
	}

	(void)lseek(d, 0, SEEK_SET);

	jso = json_object_from_fd_ex(d, 3);
	if (jso != NULL)
	{
		printf("FAIL: json_object_from_fd_ex(%s, 3)=%s\n", filename,
		       json_object_to_json_string(jso));
		json_object_put(jso);
	}
	else
	{
		printf("OK: correctly unable to parse contents of valid_nested.json with low max "
		       "depth: %s\n",
		       json_util_get_last_err());
	}
	close(d);
}

static void test_read_nonexistant(void)
{
	const char *filename = "./not_present.json";

	json_object *jso = json_object_from_file(filename);
	if (jso != NULL)
	{
		printf("FAIL: json_object_from_file(%s) returned %p when NULL expected\n", filename,
		       (void *)jso);
		json_object_put(jso);
	}
	else
	{
		printf("OK: json_object_from_file(%s) correctly returned NULL: %s\n", filename,
		       json_util_get_last_err());
	}
}
#ifndef _WIN32
static void test_read_error_after_result(void)
{
	const char *values[] = {"{} trailing", "[!"};
	size_t i;

	for (i = 0; i < sizeof(values) / sizeof(*values); i++)
	{
		int fds[2], flags;
		assert(pipe(fds) == 0);
		flags = fcntl(fds[0], F_GETFL);
		assert(flags >= 0 && fcntl(fds[0], F_SETFL, flags | O_NONBLOCK) == 0);
		assert(write(fds[1], values[i], strlen(values[i])) == (ssize_t)strlen(values[i]));
		assert(json_object_from_fd(fds[0]) == NULL);
		assert(strstr(json_util_get_last_err(), "error reading fd") != NULL);
		assert(close(fds[0]) == 0);
		assert(close(fds[1]) == 0);
	}
}

static void test_read_closed(void)
{
	// Test reading from a closed fd
	int d = open("/dev/null", O_RDONLY);
	if (d < 0)
	{
		puts("FAIL: unable to open");
		return;
	}
	// Copy over to a fixed fd number so test output is consistent.
	int fixed_d = 10;
	if (dup2(d, fixed_d) < 0)
	{
		printf("FAIL: unable to dup to fd %d", fixed_d);
	}
	close(d);
	close(fixed_d);

	json_object *jso = json_object_from_fd(fixed_d);
	if (jso != NULL)
	{
		printf("FAIL: read from closed fd returning non-NULL: %p\n", (void *)jso);
		fflush(stdout);
		printf("  jso=%s\n", json_object_to_json_string(jso));
		json_object_put(jso);
		return;
	}
	printf("OK: json_object_from_fd(closed_fd), "
	       "expecting NULL, EBADF, got:NULL, %s\n",
	       json_util_get_last_err());
}
#endif

static void test_read_fd_equal(const char *testdir)
{
	char filename[PATH_MAX];
	(void)snprintf(filename, sizeof(filename), "%s/valid_nested.json", testdir);

	json_object *jso = json_object_from_file(filename);
	int flags = O_RDONLY;
#ifdef O_BINARY
	// This fixes Windows which otherwise opens this in text mode and returns different counts
	flags |= O_BINARY;
#endif
	int d = open(filename, flags);
	if (d < 0)
	{
		fprintf(stderr, "FAIL: unable to open %s: %s\n", filename, strerror(errno));
		exit(EXIT_FAILURE);
	}
	json_object *new_jso = json_object_from_fd(d);
	close(d);

	printf("OK: json_object_from_file(valid.json)=%s\n", json_object_to_json_string(jso));
	printf("OK: json_object_from_fd(valid.json)=%s\n", json_object_to_json_string(new_jso));
	json_object_put(jso);
	json_object_put(new_jso);
}
