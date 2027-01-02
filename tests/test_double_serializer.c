/*
* Tests if the format string for double serialization is handled correctly
*/

#ifdef NDEBUG
#undef NDEBUG
#endif
#include "config.h"
#include <float.h>
#include <stdio.h>
#include <string.h>

#include "json_object.h"
#include "json_object_private.h"
#include "printbuf.h"

/* Avoid compiler warnings about diving by constant zero */
double zero_dot_zero = 0.0;

int main(int argc, char **argv)
{
	struct json_object *obj = json_object_new_double(0.5);
	char udata[] = "test";

	printf("Test default serializer:\n");
	printf("obj.to_string(standard)=%s\n", json_object_to_json_string(obj));

	printf("Test default serializer with custom userdata:\n");
	obj->_userdata = udata;
	printf("obj.to_string(userdata)=%s\n", json_object_to_json_string(obj));

	printf("Test explicit serializer with custom userdata:\n");
	json_object_set_serializer(obj, json_object_double_to_json_string, udata, NULL);
	printf("obj.to_string(custom)=%s\n", json_object_to_json_string(obj));

	printf("Test reset serializer:\n");
	json_object_set_serializer(obj, NULL, NULL, NULL);
	printf("obj.to_string(reset)=%s\n", json_object_to_json_string(obj));

	json_object_put(obj);
	printf("Test no zero reset serializer:\n");
	obj = json_object_new_double(3.1415000);
	char data[] = "%.17g";
	json_object_set_serializer(obj, json_object_double_to_json_string, data, NULL);
	printf("obj.to_string(reset)=%s\n", json_object_to_json_string_ext(obj, 4));

	json_object_put(obj);
	/* NOZERO must only trim the fraction, never the exponent */
	obj = json_object_new_double(1.5e20);
	printf("obj(1.5e20).to_string(nozero)=%s\n",
	       json_object_to_json_string_ext(obj, JSON_C_TO_STRING_NOZERO));
	json_object_put(obj);
	obj = json_object_new_double(1.5e20);
	char data_e[] = "%.3e";
	json_object_set_serializer(obj, json_object_double_to_json_string, data_e, NULL);
	printf("obj(1.5e20).to_string(%%.3e,nozero)=%s\n",
	       json_object_to_json_string_ext(obj, JSON_C_TO_STRING_NOZERO));

	json_object_put(obj);
	obj = json_object_new_double(0.52381);

	printf("obj.to_string(default format)=%s\n", json_object_to_json_string(obj));
	if (json_c_set_serialization_double_format("x%0.3fy", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj.to_string(with global format)=%s\n", json_object_to_json_string(obj));
#ifdef HAVE___THREAD
	if (json_c_set_serialization_double_format("T%0.2fX", JSON_C_OPTION_THREAD) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj.to_string(with thread format)=%s\n", json_object_to_json_string(obj));
	if (json_c_set_serialization_double_format("Ttttttttttttt%0.2fxxxxxxxxxxxxxxxxxxX",
	                                           JSON_C_OPTION_THREAD) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj.to_string(long thread format)=%s\n", json_object_to_json_string(obj));
	if (json_c_set_serialization_double_format(NULL, JSON_C_OPTION_THREAD) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj.to_string(back to global format)=%s\n", json_object_to_json_string(obj));
#else
	// Just fake it up, so the output matches.
	printf("obj.to_string(with thread format)=%s\n", "T0.52X");
	printf("obj.to_string(long thread format)=%s\n", "Ttttttttttttt0.52xxxxxxxxxxxxxxxxxxX");
	printf("obj.to_string(back to global format)=%s\n", "x0.524y");
#endif
	if (json_c_set_serialization_double_format(NULL, JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj.to_string(back to default format)=%s\n", json_object_to_json_string(obj));

	json_object_put(obj);

	obj = json_object_new_double(12.0);
	printf("obj(12.0).to_string(default format)=%s\n", json_object_to_json_string(obj));
	if (json_c_set_serialization_double_format("%.0f", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(12.0).to_string(%%.0f)=%s\n", json_object_to_json_string(obj));

	if (json_c_set_serialization_double_format("%.0g", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(12.0).to_string(%%.0g)=%s\n", json_object_to_json_string(obj));

	if (json_c_set_serialization_double_format("%.2g", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(12.0).to_string(%%.1g)=%s\n", json_object_to_json_string(obj));

	if (json_c_set_serialization_double_format("%.0G", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(12.0).to_string(%%.0G)=%s\n", json_object_to_json_string(obj));

	if (json_c_set_serialization_double_format("%.0E", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(12.0).to_string(%%.0E)=%s\n", json_object_to_json_string(obj));

	// Reset to default to free memory
	if (json_c_set_serialization_double_format(NULL, JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");

	json_object_put(obj);

	obj = json_object_new_double(-12.0);
	printf("obj(-12.0).to_string(default format)=%s\n", json_object_to_json_string(obj));
	json_object_put(obj);

	/* Text longer than the internal buffer must be written in full, not cut */
	char data_f[] = "%f";
	obj = json_object_new_double(1e150);
	json_object_set_serializer(obj, json_object_double_to_json_string, data_f, NULL);
	printf("obj(1e150).to_string(%%f)=%s\n", json_object_to_json_string(obj));
	printf("obj(1e150).to_string(%%f,nozero)=%s\n",
	       json_object_to_json_string_ext(obj, JSON_C_TO_STRING_NOZERO));
	json_object_put(obj);

	obj = json_object_new_double(DBL_MAX);
	json_object_set_serializer(obj, json_object_double_to_json_string, data_f, NULL);
	printf("obj(DBL_MAX).to_string(%%f) length=%zu\n", strlen(json_object_to_json_string(obj)));
	json_object_put(obj);

	char data_400[] = "%.400f";
	obj = json_object_new_double(1.0);
	json_object_set_serializer(obj, json_object_double_to_json_string, data_400, NULL);
	printf("obj(1.0).to_string(%%.400f) length=%zu\n", strlen(json_object_to_json_string(obj)));
	json_object_put(obj);

	char data_wide[] = "%500.1f";
	obj = json_object_new_double(1.5);
	json_object_set_serializer(obj, json_object_double_to_json_string, data_wide, NULL);
	printf("obj(1.5).to_string(%%500.1f) length=%zu\n",
	       strlen(json_object_to_json_string(obj)));
	json_object_put(obj);

	/* A global format that gives more than 126 bytes still gets the ".0" suffix */
	obj = json_object_new_double(1e150);
	if (json_c_set_serialization_double_format("%.300g", JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	printf("obj(1e150).to_string(global %%.300g)=%s\n", json_object_to_json_string(obj));
	if (json_c_set_serialization_double_format(NULL, JSON_C_OPTION_GLOBAL) < 0)
		printf("ERROR: json_c_set_serialization_double_format() failed");
	json_object_put(obj);

	/* Test NaN handling */
	obj = json_object_new_double(zero_dot_zero / zero_dot_zero);
	printf("obj(0.0/0.0)=%s\n", json_object_to_json_string(obj));
	json_object_put(obj);

	/* Test Infinity and -Infinity handling */
	obj = json_object_new_double(1.0 / zero_dot_zero);
	printf("obj(1.0/0.0)=%s\n", json_object_to_json_string(obj));
	json_object_put(obj);

	obj = json_object_new_double(-1.0 / zero_dot_zero);
	printf("obj(-1.0/0.0)=%s\n", json_object_to_json_string(obj));
	json_object_put(obj);

	/* json_object_double_to_json_string() is public and documented to take
	 * any destination printbuf.  It used to read a _to_json_string_context
	 * past the end of the plain struct printbuf handed to it here. */
	printf("Test explicit serializer with a plain printbuf:\n");
	obj = json_object_new_double(1.5);
	{
		struct printbuf *pb = printbuf_new();
		int rc = json_object_double_to_json_string(obj, pb, 0, 0);
		printf("direct call rc=%d pb=%s\n", rc, pb->buf);
		printbuf_free(pb);
	}
	char fmt[] = "%.2f";
	json_object_set_serializer(obj, json_object_double_to_json_string, fmt, NULL);
	{
		struct printbuf *pb = printbuf_new();
		int rc = json_object_double_to_json_string(obj, pb, 0, 0);
		printf("direct call with format rc=%d pb=%s\n", rc, pb->buf);
		printbuf_free(pb);
	}
	json_object_put(obj);

	return 0;
}
