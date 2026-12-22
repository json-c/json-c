#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json.h"

/*
 * json_object_set_string_len() scanned the new value with strnlen() before it
 * validated the length, so a negative length reached strnlen() as SIZE_MAX and
 * read past the end of a buffer that is not nul terminated.  The length was
 * rejected afterwards, but the scan had already happened.
 *
 * The crashing case needs an unmapped page after the buffer, so it runs in a
 * forked child on systems that have mmap().
 */
#ifndef _WIN32
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static int scan_past_end(void)
{
	long page_size = sysconf(_SC_PAGESIZE);
	char *region;
	int rc;
	struct json_object *jso;

	if (page_size <= 0)
		return 77; /* skip */
	region = mmap(NULL, 2 * (size_t)page_size, PROT_READ | PROT_WRITE,
	              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (region == MAP_FAILED)
		return 77; /* skip */
	memset(region, 'A', (size_t)page_size); /* no nul anywhere in the page */
	if (mprotect(region + page_size, (size_t)page_size, PROT_NONE) != 0)
	{
		munmap(region, 2 * (size_t)page_size);
		return 77; /* skip */
	}

	jso = json_object_new_string("x");
	assert(jso != NULL);
	/* Must return 0 without reading region at all. */
	rc = json_object_set_string_len(jso, region, -1);
	json_object_put(jso);

	munmap(region, 2 * (size_t)page_size);
	return rc == 0 ? 0 : 1;
}
#endif

int main(void)
{
	struct json_object *jso = json_object_new_string("abc");

	assert(jso != NULL);

	/* Valid lengths are unaffected. */
	assert(json_object_set_string_len(jso, "a\0b", 3) == 1);
	assert(json_object_get_string_len(jso) == 3);
	assert(json_object_has_embedded_nul(jso));
	assert(json_object_set_string_len(jso, "abcdef", 6) == 1);
	assert(json_object_get_string_len(jso) == 6);

	/* A negative length is rejected. */
	assert(json_object_set_string_len(jso, "abcdef", -1) == 0);
	assert(json_object_get_string_len(jso) == 6);
	json_object_put(jso);

#ifndef _WIN32
	{
		pid_t pid = fork();
		int status = 0;
		if (pid == 0)
			_exit(scan_past_end());
		if (pid > 0 && waitpid(pid, &status, 0) == pid)
		{
			if (WIFSIGNALED(status))
			{
				printf("FAIL: a negative length read past the buffer (signal %d)\n",
				       WTERMSIG(status));
				return 1;
			}
			assert(WIFEXITED(status));
			if (WEXITSTATUS(status) != 0 && WEXITSTATUS(status) != 77)
			{
				printf("FAIL: unexpected child status %d\n", WEXITSTATUS(status));
				return 1;
			}
		}
	}
#endif

	puts("PASS");
	return 0;
}
