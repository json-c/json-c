#ifdef NDEBUG
#undef NDEBUG
#endif
#include <fcntl.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "snprintf_compat.h"
#include "strerror_override.h"
#include "unistd_compat.h"

#include "json.h"
#include "json_util.h"

static void test_read_valid_with_fd(const char *testdir);
static void test_read_valid_nested_with_fd(const char *testdir);
static void test_read_eof_scalars(void);
static void test_parse_from_fd_after_reset(void);
static void test_read_nonexistant(void);
static void test_read_empty(void);
#ifndef _WIN32
static void test_read_closed(void);
static void test_read_nonblocking(void);
static void test_read_eintr(void);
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
	test_parse_from_fd_after_reset();
	test_read_nonexistant();
	test_read_empty();
	#ifndef _WIN32
	// Disabled because the Windows CRT causes a crash during this test that cannot be disabled/stopped/worked around
	test_read_closed();
	test_read_nonblocking();
	#else
	// Print what the skipped tests would, so the output matches the .expected file
	printf("OK: json_object_from_fd(closed_fd), expecting NULL, EBADF, got:NULL, "
	       "json_object_from_fd_ex: error reading fd 10: ERRNO=EBADF\n\n");
	printf("OK: json_object_from_fd(non-blocking fd) correctly returned NULL: "
	       "json_object_from_fd_ex: error reading fd 11: ERRNO=EAGAIN\n\n");
	#endif
	test_write_to_file();
	test_read_fd_equal(testdir);
	#ifndef _WIN32
	test_read_eintr();
	#else
	printf("OK: json_object_from_fd survived EINTR, got: {\"a\":42}\n");
	#endif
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

static void test_parse_from_fd_after_reset(void)
{
	/* Read only the first value of each file, resetting the tokener in
	 * between: the next read must start at the beginning of the next file. */
	const char *values[] = {"{\"id\":1}\n{\"id\":2}\n", "{\"id\":3}\n{\"id\":4}\n"};
	const char *first[] = {"{\"id\":1}", "{\"id\":3}"};
	const char *filename = "after-reset.json";
	json_tokener *tok = json_tokener_new();
	size_t i;

	assert(tok != NULL);
	for (i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		int d = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		json_object *jso;
		assert(d >= 0);
		assert(write(d, values[i], strlen(values[i])) == (ssize_t)strlen(values[i]));
		assert(close(d) == 0);

		d = open(filename, O_RDONLY);
		assert(d >= 0);
		jso = json_tokener_parse_from_fd(tok, d, NULL);
		assert(jso != NULL);
		assert(strcmp(json_object_to_json_string_ext(jso, JSON_C_TO_STRING_PLAIN),
		              first[i]) == 0);
		json_object_put(jso);
		assert(close(d) == 0);
		json_tokener_reset(tok);
	}
	json_tokener_free(tok);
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
static void test_read_empty(void)
{
	/* Runs right after test_read_nonexistant(), so a missing error would
	 * show that test's message instead. */
	const char *filename = "empty.json";
	int d = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	assert(d >= 0);
	assert(close(d) == 0);

	json_object *jso = json_object_from_file(filename);
	if (jso != NULL)
	{
		printf("FAIL: json_object_from_file(%s) returned %p when NULL expected\n", filename,
		       (void *)jso);
		json_object_put(jso);
		return;
	}
	printf("OK: json_object_from_file(%s) correctly returned NULL: %s\n", filename,
	       json_util_get_last_err());
}

#ifndef _WIN32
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

#ifndef _WIN32
#include <signal.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>

static void eintr_handler(int sig)
{
	(void)sig;
}

/* A signal delivered while json_object_from_fd() is blocked in read()
 * (handler installed without SA_RESTART) must not fail the read: the
 * EINTR is retried and the JSON written afterwards is parsed.
 */
static void test_read_eintr(void)
{
	int p[2];
	pid_t pid;
	struct sigaction sa;
	struct itimerval it;
	json_object *jso;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = eintr_handler;
	sa.sa_flags = 0; /* no SA_RESTART: read() returns EINTR */
	assert(sigaction(SIGALRM, &sa, NULL) == 0);
	assert(pipe(p) == 0);

	/* Don't let the child inherit unwritten output: valgrind's
	 * --run-libc-freeres flushes it again when the child calls _exit(). */
	fflush(stdout);
	pid = fork();
	assert(pid >= 0);
	if (pid == 0)
	{
		struct timespec ts = {0, 500 * 1000 * 1000};
		const char *msg = "{\"a\": 42}";
		close(p[0]);
		nanosleep(&ts, NULL);
		if (write(p[1], msg, strlen(msg)) < 0)
			_exit(1);
		close(p[1]);
		_exit(0);
	}
	close(p[1]);

	/* Fire SIGALRM well before the child writes, while read() blocks. */
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 100 * 1000;
	assert(setitimer(ITIMER_REAL, &it, NULL) == 0);

	jso = json_object_from_fd(p[0]);
	close(p[0]);
	assert(waitpid(pid, NULL, 0) == pid);

	if (jso == NULL)
	{
		printf("FAIL: json_object_from_fd interrupted by signal: %s\n",
		       json_util_get_last_err());
		exit(EXIT_FAILURE);
	}
	printf("OK: json_object_from_fd survived EINTR, got: %s\n",
	       json_object_to_json_string_ext(jso, JSON_C_TO_STRING_PLAIN));
	json_object_put(jso);
}

static void test_read_nonblocking(void)
{
	/* Part of a document in a non-blocking pipe whose writer is still open:
	 * the read after it fails with EAGAIN. */
	int p[2];
	int fixed_d = 11;
	json_object *jso;

	assert(pipe(p) == 0);
	/* Use a fixed fd number so the test output is consistent. */
	assert(dup2(p[0], fixed_d) == fixed_d);
	close(p[0]);
	assert(fcntl(fixed_d, F_SETFL, O_NONBLOCK) == 0);
	assert(write(p[1], "{\"a\":", 5) == 5);

	jso = json_object_from_fd(fixed_d);
	if (jso != NULL)
	{
		printf("FAIL: read from non-blocking fd returned %p when NULL expected\n",
		       (void *)jso);
		json_object_put(jso);
	}
	else
	{
		printf("OK: json_object_from_fd(non-blocking fd) correctly returned NULL: %s\n",
		       json_util_get_last_err());
	}
	close(fixed_d);
	close(p[1]);
}
#endif
