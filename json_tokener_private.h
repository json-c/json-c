/* Internal parser interface for the streaming fd reader. */
#ifndef JSON_TOKENER_PRIVATE_H
#define JSON_TOKENER_PRIVATE_H

#include "json_tokener.h"

/* With finish_at_boundary cleared, keep reading trailing whitespace and
 * comments through subsequent chunks until a delimiter or EOF is seen. */
#if defined(__GNUC__) && __GNUC__ >= 4
__attribute__((visibility("hidden")))
#endif
struct json_object *json_tokener_parse_ex_internal(struct json_tokener *tok, const char *str,
                                                   int len, int finish_at_boundary);

#endif
