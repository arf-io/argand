#ifndef ARGAND_JSON_H
#define ARGAND_JSON_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A strict, bounded JSON reader and writer for untrusted input.
 *
 * The reader accepts RFC 8259 JSON with these additional rules: strings are
 * valid UTF-8 without raw control characters, escapes pair surrogates, object
 * keys are unique after unescaping, and numbers convert to the correctly
 * rounded binary64 value with magnitude at most 1e100 (larger magnitudes and
 * exponents are rejected, not saturated). Whitespace is space, tab, CR, LF. */

typedef enum ArgandJsonType {
    ARGAND_JSON_OBJECT = 1, ARGAND_JSON_ARRAY, ARGAND_JSON_STRING, ARGAND_JSON_NUMBER,
    ARGAND_JSON_TRUE, ARGAND_JSON_FALSE, ARGAND_JSON_NULL
} ArgandJsonType;

/* Zero members select the stock limits: 16 MiB of text, 16384 tokens and
 * a nesting depth of 24 values (a scalar inside 23 containers). */
typedef struct ArgandJsonLimits { size_t bytes, tokens; uint32_t depth; } ArgandJsonLimits;

/* Tokens are stored in document order. A container's members follow it;
 * next is the index just past its subtree. count is the number of array
 * items or object members. An object member is a key token (a string)
 * followed by its value. start and end are byte offsets into the text. */
typedef struct ArgandJsonToken {
    ArgandJsonType type;
    uint32_t start, end, next, count;
    double number;
} ArgandJsonToken;

#define ARGAND_JSON_NONE UINT32_MAX

typedef struct ArgandJson ArgandJson;
typedef struct ArgandJsonError { size_t offset; char message[96]; } ArgandJsonError;

/* Parse one complete value with an owned copy of the text. On failure the
 * error (optional) records the byte offset and reason and out is unchanged. */
ArgandResult argand_json_parse(const ArgandAllocator *allocator, ArgandByteView text, const ArgandJsonLimits *limits,
                               ArgandJson **out, ArgandJsonError *error);
void argand_json_destroy(ArgandJson *json);
size_t argand_json_count(const ArgandJson *json);
/* NULL for an index out of range. Index 0 is the root. */
const ArgandJsonToken *argand_json_token(const ArgandJson *json, uint32_t index);
ArgandByteView argand_json_text(const ArgandJson *json);
/* The exact source bytes of one value, escapes included. */
ArgandByteView argand_json_span(const ArgandJson *json, uint32_t index);
/* The value of a member, or ARGAND_JSON_NONE when the token is not an object
 * or has no such key. Keys compare after unescaping. */
uint32_t argand_json_field(const ArgandJson *json, uint32_t object, const char *key);
/* Walk children: first returns the first item (array) or key (object),
 * after returns the following one; both return ARGAND_JSON_NONE at the end. */
uint32_t argand_json_first(const ArgandJson *json, uint32_t container);
uint32_t argand_json_after(const ArgandJson *json, uint32_t container, uint32_t child);
/* Decode a string token to UTF-8 and a terminating NUL. A decoded NUL,
 * a non-string token or too small a capacity fails. length is optional. */
ArgandResult argand_json_string(const ArgandJson *json, uint32_t index, char *out, size_t capacity, size_t *length);
/* Decode a string token to Unicode scalars. count receives the full count
 * even when capacity is too small (INSUFFICIENT_BUFFER). */
ArgandResult argand_json_scalars(const ArgandJson *json, uint32_t index, uint32_t *out, size_t capacity, size_t *count);
bool argand_json_string_equal(const ArgandJson *json, uint32_t index, const char *utf8);
/* Deep, type-strict equality: numbers by value, strings by scalars and
 * objects regardless of member order. */
bool argand_json_equal(const ArgandJson *a, uint32_t ai, const ArgandJson *b, uint32_t bi);

/* Exact decimal conversion of one JSON number spelling. */
ArgandResult argand_json_decimal(ArgandByteView text, double *out);
/* The exact decimal expansion of a finite binary64 value of magnitude at
 * most 1e100; integers have no point and negative zero is "-0.0". Needs at
 * most 1080 bytes including the terminating NUL. */
ArgandResult argand_json_number_format(double value, char *out, size_t capacity, size_t *length);

/* A growable output buffer that inserts commas itself. The first failure
 * is sticky: later writes do nothing and argand_json_writer_status reports it.
 * A limit of zero selects the stock text limit. */
typedef struct ArgandJsonWriter ArgandJsonWriter;
/* Strict RFC 4648 base64 with padding (whitespace is not allowed), for
 * binary resources carried in JSON strings. NULL out queries the decoded
 * length; a short capacity is OUT_OF_RANGE and writes nothing. */
ArgandResult argand_base64_decode(ArgandByteView text, void *out, size_t capacity, size_t *count);
ArgandResult argand_json_writer_create(const ArgandAllocator *allocator, size_t limit, ArgandJsonWriter **out);
void argand_json_writer_destroy(ArgandJsonWriter *writer);
void argand_json_writer_reset(ArgandJsonWriter *writer);
ArgandResult argand_json_writer_status(const ArgandJsonWriter *writer);
ArgandByteView argand_json_writer_view(const ArgandJsonWriter *writer);
/* Begin an object ('{') or array ('['). End closes the innermost one. */
ArgandResult argand_json_write_begin(ArgandJsonWriter *writer, char bracket);
ArgandResult argand_json_write_end(ArgandJsonWriter *writer);
ArgandResult argand_json_write_key(ArgandJsonWriter *writer, const char *key);
ArgandResult argand_json_write_string(ArgandJsonWriter *writer, ArgandByteView utf8);
ArgandResult argand_json_write_text(ArgandJsonWriter *writer, const char *utf8);
ArgandResult argand_json_write_number(ArgandJsonWriter *writer, double value);
ArgandResult argand_json_write_integer(ArgandJsonWriter *writer, int64_t value);
ArgandResult argand_json_write_bool(ArgandJsonWriter *writer, bool value);
ArgandResult argand_json_write_null(ArgandJsonWriter *writer);
/* One complete, already valid JSON value written verbatim. */
ArgandResult argand_json_write_raw(ArgandJsonWriter *writer, ArgandByteView json);

#ifdef __cplusplus
}
#endif
#endif
