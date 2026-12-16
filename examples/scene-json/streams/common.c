#include "streams.h"

#include <string.h>

const char *param_text(const ArgandJson *params, uint32_t at, const char *name, char *buffer, size_t size)
{
    buffer[0] = 0;
    const uint32_t field = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    if (field != ARGAND_JSON_NONE) argand_json_string(params, field, buffer, size, NULL);
    return buffer;
}

bool param_number(const ArgandJson *params, uint32_t at, const char *name, double *out)
{
    const uint32_t field = params ? argand_json_field(params, at, name) : ARGAND_JSON_NONE;
    const ArgandJsonToken *t = field != ARGAND_JSON_NONE ? argand_json_token(params, field) : NULL;
    if (!t || t->type != ARGAND_JSON_NUMBER) return false;
    *out = t->number;
    return true;
}
