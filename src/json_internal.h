#ifndef ARGAND_INTERNAL_JSON_H
#define ARGAND_INTERNAL_JSON_H

#include <argand/json.h>

/* The fewest digits that read back as the same number, written out without an exponent and without a sign for zero: 0.1,
 * where argand_json_number_format has all 55 digits of what is stored. At most 128 bytes with its end. */
enum { ARGAND_NUMBER_BYTES = 128 };
ArgandResult argand_json_number_short(double value, char out[ARGAND_NUMBER_BYTES], size_t *length);

#endif
