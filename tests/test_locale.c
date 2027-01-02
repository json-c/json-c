#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "json.h"
#include "json_tokener.h"
#include "snprintf_compat.h"

#ifdef HAVE_LOCALE_H
#include <locale.h>
#endif /* HAVE_LOCALE_H */
#ifdef HAVE_XLOCALE_H
#include <xlocale.h>
#endif

int main(int argc, char **argv)
{
	json_object *new_obj;
#ifdef HAVE_SETLOCALE
	setlocale(LC_NUMERIC, "de_DE");
#endif

	char buf1[10], buf2[10];
	// Should result in "0,1", if the locale is installed.
	// Regardless of what it generates, we check that it's
	// consistent below.
	(void)snprintf(buf1, sizeof(buf1), "%f", 0.1);

	MC_SET_DEBUG(1);

	new_obj = json_tokener_parse("[1.2,3.4,123456.78,5.0,2.3e10]");

	(void)snprintf(buf2, sizeof(buf2), "%f", 0.1);
	if (strcmp(buf1, buf2) != 0)
		printf("ERROR: Original locale not restored \"%s\" != \"%s\"", buf1, buf2);

	// json_object_get_double() on a json_type_string must not depend on the
	// locale's decimal point.  Under a comma-radix locale such as de_DE the
	// '.' used to be treated as a stray char, so "19.95" came back as 0.
	// (If the de_DE locale isn't installed we're still in "C" here, where
	// this passes anyway, so the check is safe to always run.)
	{
		json_object *numstr = json_object_new_string("19.95");
		double d = json_object_get_double(numstr);
		assert(d > 19.94 && d < 19.96);
		json_object_put(numstr);
	}

#ifdef HAVE_SETLOCALE
	setlocale(LC_NUMERIC, "C");
#endif

	// Explicitly print each value, to avoid having the "special"
	// serialization done for parsed doubles simply re-emit the original
	// string that was parsed.  (see json_object_new_double_s())
	printf("new_obj.to_string()=[");
	unsigned int ii;
	for (ii = 0; ii < json_object_array_length(new_obj); ii++)
	{
		json_object *val = json_object_array_get_idx(new_obj, ii);
		printf("%s%.2lf", (ii > 0) ? "," : "", json_object_get_double(val));
	}
	printf("]\n");

	printf("new_obj.to_string()=%s\n",
	       json_object_to_json_string_ext(new_obj, JSON_C_TO_STRING_NOZERO));
	json_object_put(new_obj);

	// The decimal point can also be longer than one byte: it is U+066B in
	// ps_AF with glibc and in fa_IR on macOS.  (As above, the result is the
	// same if the locale isn't installed.)  The Microsoft C runtime only uses
	// the first byte of the decimal point, so stay in "C" there.
#if defined(HAVE_SETLOCALE) && !defined(_WIN32)
	if (setlocale(LC_NUMERIC, "ps_AF.UTF-8") == NULL)
		(void)setlocale(LC_NUMERIC, "fa_IR.UTF-8");
#endif
	new_obj = json_object_new_array();
	json_object_array_add(new_obj, json_object_new_double(0.5));
	json_object_array_add(new_obj, json_object_new_double(-1.25));
	json_object_array_add(new_obj, json_object_new_double(3));
	json_object_array_add(new_obj, json_object_new_double(1.5e300));
	printf("new_double: %s\n", json_object_to_json_string_ext(new_obj, JSON_C_TO_STRING_PLAIN));
	json_c_set_serialization_double_format("%.3f", JSON_C_OPTION_GLOBAL);
	json_object_array_del_idx(new_obj, 3, 1);
	printf("nozero: %s\n", json_object_to_json_string_ext(new_obj, JSON_C_TO_STRING_NOZERO));
	json_c_set_serialization_double_format(NULL, JSON_C_OPTION_GLOBAL);
	json_object_put(new_obj);

	new_obj = json_object_new_string("-19.5");
	printf("string to double: %d\n", json_object_get_double(new_obj) == -19.5);
	json_object_put(new_obj);

	// Trailing characters must still be rejected.
	new_obj = json_object_new_string("19.5x");
	printf("trailing char: %d\n", json_object_get_double(new_obj) == 0.0);
	json_object_put(new_obj);

	return 0;
}
