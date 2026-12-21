#ifndef __json_c_initializer_h
#define __json_c_initializer_h

/**
 * @file
 * @brief Do not use, json-c internal, may be changed or removed at any time.
 */

/*
 * JSON_C_INITIALIZER(f) defines a function f that runs when the library is
 * loaded, before main(), on MSVC as well as GCC/Clang.  Use it as:
 *
 *   JSON_C_INITIALIZER(my_init)
 *   {
 *   	...
 *   }
 *
 * From the initializer/finalizer sample at
 * https://gist.github.com/tenmyo/dde01e838cdaf14c8353fbad03ab9bc8
 * (see also https://stackoverflow.com/a/2390626), Rev.5,
 * 2010-2016 Joe Lowe, released into the public domain.
 */

#ifdef __cplusplus
#define JSON_C_INITIALIZER(f)        \
	static void f(void);         \
	struct f##_t_                \
	{                            \
		f##_t_(void) { f(); } \
	};                           \
	static f##_t_ f##_;          \
	static void f(void)
#elif defined(_MSC_VER)
#pragma section(".CRT$XCU", read)
#define JSON_C_INITIALIZER2_(f, p)                               \
	static void f(void);                                     \
	__declspec(allocate(".CRT$XCU")) void (*f##_)(void) = f; \
	__pragma(comment(linker, "/include:" p #f "_"))          \
	static void f(void)
#ifdef _WIN64
#define JSON_C_INITIALIZER(f) JSON_C_INITIALIZER2_(f, "")
#else
#define JSON_C_INITIALIZER(f) JSON_C_INITIALIZER2_(f, "_")
#endif
#else
#define JSON_C_INITIALIZER(f)                             \
	static void f(void) __attribute__((constructor)); \
	static void f(void)
#endif

#endif
