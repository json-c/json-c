#ifdef NDEBUG
#undef NDEBUG
#endif
#include "config.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

#include "json.h"

static pthread_mutex_t start = PTHREAD_MUTEX_INITIALIZER;

static void *hash_key(void *arg)
{
	unsigned long *hash = arg;
	struct json_object *obj = json_object_new_object();
	assert(obj != NULL);
	assert(pthread_mutex_lock(&start) == 0);
	assert(pthread_mutex_unlock(&start) == 0);
	/* For the empty key hashlittle returns its initial value plus a constant. */
	*hash = lh_get_hash(json_object_get_object(obj), "");
	assert(json_object_object_add(obj, "", NULL) == 0);
	assert(json_object_object_get_ex(obj, "", NULL));
	json_object_put(obj);
	return NULL;
}

int main(void)
{
	pthread_t threads[8];
	unsigned long hashes[8];
	int i;

	/* Race first use under ThreadSanitizer only with atomic loads, CAS and the default seed source. */
#if !defined __ATOMIC_RELAXED || defined ENABLE_RDRAND || defined OVERRIDE_GET_RANDOM_SEED || \
    !((SIZEOF_INT == 4 && defined __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4) ||                      \
      (SIZEOF_INT == 8 && defined __GCC_HAVE_SYNC_COMPARE_AND_SWAP_8) ||                      \
      (SIZEOF_INT == 2 && defined __GCC_HAVE_SYNC_COMPARE_AND_SWAP_2))
	hash_key(&hashes[0]);
#endif
	/* Start hashing in the workers only after all have been created. */
	assert(pthread_mutex_lock(&start) == 0);
	for (i = 0; i < 8; i++)
		assert(pthread_create(&threads[i], NULL, hash_key, &hashes[i]) == 0);
	assert(pthread_mutex_unlock(&start) == 0);
	for (i = 0; i < 8; i++)
	{
		assert(pthread_join(threads[i], NULL) == 0);
		assert(hashes[i] == hashes[0]);
	}
	puts("PASS");
	return 0;
}
