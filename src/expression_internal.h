#ifndef ARGAND_EXPRESSION_INTERNAL_H
#define ARGAND_EXPRESSION_INTERNAL_H

#include <argand/expression.h>

/* What an expression's host leaves read: the clock itself, a number that
 * outgrows +-1e12, or motion that only follows it. Either way its result
 * changes with time alone. */
enum { ARGAND_EXPRESSION_CLOCK = 1u << 0, ARGAND_EXPRESSION_MOTION = 1u << 1 };
/* Reads such a leaf as a number, without writing JSON and reading it back;
 * false leaves it to the host's evaluate. context is the host's. */
typedef bool (*ArgandExpressionSample)(void *context, const ArgandJson *json, uint32_t token, uint64_t reference, double *out);
void argand_expression_mark(ArgandExpression *expression, unsigned reads, ArgandExpressionSample sample);
bool argand_expression_moves(const ArgandExpression *expression);
/* The formula reads a clock, or a value a clock wrote: its numbers may pass
 * +-1e12, up to 2^53 - 1 for the result. */
bool argand_expression_wide(const ArgandExpression *expression, const ArgandStore *store);
/* argand_store_set_number for the result of such a formula. */
ArgandResult argand_store_set_clock(ArgandStore *store, uint32_t slot, double value);

#endif
