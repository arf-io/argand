/* The bundled math returns pinned bits. numeric_table.inc lists inputs and
 * the exact result bits each bundled function must return for them; the
 * results were recorded once and every build is checked against them. With
 * --dump COUNT SEED the test prints "name x y result" in hex for seeded
 * inputs, for comparison with a reference implementation. */
#include <argand/numeric.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

typedef struct Row { const char *name; uint64_t x, y, expected; } Row;
static const Row rows[] = {
#include "numeric_table.inc"
};

static double from_bits(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static uint64_t to_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static int evaluate(const char *name, double x, double y, double *out)
{
    static const struct { const char *name; double (*one)(double); double (*two)(double, double); } table[] = {
        {"sin", argand_sin, NULL}, {"cos", argand_cos, NULL}, {"tan", argand_tan, NULL}, {"atan", argand_atan, NULL},
        {"atan2", NULL, argand_atan2}, {"exp", argand_exp, NULL}, {"expm1", argand_expm1, NULL},
        {"log", argand_log, NULL}, {"log1p", argand_log1p, NULL}, {"pow", NULL, argand_pow},
        {"cbrt", argand_cbrt, NULL}, {"hypot", NULL, argand_hypot},
    };
    for (size_t i = 0; i < sizeof table / sizeof *table; ++i)
        if (!strcmp(table[i].name, name)) {
            *out = table[i].one ? table[i].one(x) : table[i].two(x, y);
            return 1;
        }
    return 0;
}

static uint64_t next(uint64_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

/* Inputs spread over the ranges each function is used in, plus raw bit
 * patterns that reach subnormals, huge arguments and special values. */
static double input(uint64_t *state, int kind)
{
    const uint64_t r = next(state);
    const double unit = (double)(r >> 11) * 0x1p-53;
    switch (kind % 6) {
    case 0: return (unit * 2 - 1) * 8;
    case 1: return (unit * 2 - 1) * 1e3;
    case 2: return (unit * 2 - 1) * 1e9;
    case 3: return unit;
    case 4: return ldexp(unit + .5, (int)(next(state) % 2100) - 1074);
    default: return from_bits(next(state));
    }
}

static void dump(unsigned long count, uint64_t seed)
{
    static const char *names[] = {"sin", "cos", "tan", "atan", "atan2", "exp", "expm1", "log",
                                  "log1p", "pow", "cbrt", "hypot"};
    uint64_t state = seed ? seed : 1;
    for (size_t f = 0; f < sizeof names / sizeof *names; ++f)
        for (unsigned long i = 0; i < count; ++i) {
            double x = input(&state, (int)i), y = input(&state, (int)(i / 6));
            if (!strcmp(names[f], "pow") && i % 3 == 0) x = fabs(x);
            if (!strcmp(names[f], "pow") && i % 5 == 0) y = (double)(int64_t)(y * 4) / 4;
            double result;
            evaluate(names[f], x, y, &result);
            printf("%s %016llx %016llx %016llx\n", names[f], (unsigned long long)to_bits(x),
                   (unsigned long long)to_bits(y), (unsigned long long)to_bits(result));
        }
}

static void annex_f(void)
{
    const double inf = INFINITY, nan = NAN;
    CHECK(argand_pow(1, nan) == 1 && argand_pow(1, inf) == 1 && argand_pow(1, -inf) == 1);
    CHECK(argand_pow(-1, inf) == 1 && argand_pow(-1, -inf) == 1);
    CHECK(argand_pow(nan, 0) == 1 && argand_pow(nan, -0.0) == 1 && argand_pow(inf, 0) == 1);
    CHECK(isnan(argand_pow(nan, 1)) && isnan(argand_pow(2, nan)) && isnan(argand_pow(-2, .5)));
    CHECK(argand_pow(.5, inf) == 0 && argand_pow(2, inf) == inf && argand_pow(.5, -inf) == inf && argand_pow(2, -inf) == 0);
    CHECK(argand_pow(-0.0, 3) == 0 && signbit(argand_pow(-0.0, 3)) && argand_pow(-0.0, -3) == -inf);
    CHECK(argand_pow(0, -2) == inf && argand_pow(-inf, 3) == -inf && argand_pow(-inf, -3) == 0 && signbit(argand_pow(-inf, -3)));
    CHECK(argand_pow(2, 10) == 1024 && argand_pow(10, 15) == 1e15 && argand_pow(4, .5) == 2);
    CHECK(argand_hypot(inf, nan) == inf && argand_hypot(nan, -inf) == inf && isnan(argand_hypot(nan, 1)));
    CHECK(argand_hypot(3, 4) == 5 && argand_hypot(-0.0, 0) == 0 && argand_hypot(1.5e308, 1.5e308) == inf && argand_hypot(1e308, 1e308) == 0x1.92c80954c51f5p+1023);
    CHECK(argand_exp(-inf) == 0 && argand_exp(inf) == inf && argand_exp(0) == 1 && argand_exp(710) == inf && argand_exp(-746) == 0);
    CHECK(argand_expm1(-inf) == -1 && argand_expm1(inf) == inf && signbit(argand_expm1(-0.0)));
    CHECK(argand_log(0) == -inf && argand_log(-0.0) == -inf && isnan(argand_log(-1)) && argand_log(1) == 0 && argand_log(inf) == inf);
    CHECK(argand_log1p(-1) == -inf && isnan(argand_log1p(-2)) && signbit(argand_log1p(-0.0)));
    CHECK(argand_cbrt(-27) == -3 && argand_cbrt(inf) == inf && signbit(argand_cbrt(-0.0)));
    CHECK(isnan(argand_sin(inf)) && isnan(argand_cos(-inf)) && isnan(argand_tan(inf)) && signbit(argand_sin(-0.0)));
    CHECK(argand_atan(inf) == 0x1.921fb54442d18p+0 && argand_atan2(0, -1) == 0x1.921fb54442d18p+1);
    CHECK(signbit(argand_atan2(-0.0, 1)) && argand_atan2(-0.0, -1) == -0x1.921fb54442d18p+1);
}

/* Read "name xbits ybits" lines and print each result's bits. */
static int eval_stdin(void)
{
    char name[16];
    unsigned long long x, y;
    while (scanf("%15s %llx %llx", name, &x, &y) == 3) {
        double result;
        if (!evaluate(name, from_bits(x), from_bits(y), &result)) return EXIT_FAILURE;
        printf("%016llx\n", (unsigned long long)to_bits(result));
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--eval")) return eval_stdin();
    if (argc == 4 && !strcmp(argv[1], "--dump")) {
        dump(strtoul(argv[2], NULL, 10), strtoull(argv[3], NULL, 10));
        return 0;
    }
    CHECK(sizeof rows / sizeof *rows > 100);
    for (size_t i = 0; i < sizeof rows / sizeof *rows; ++i) {
        double result;
        CHECK(evaluate(rows[i].name, from_bits(rows[i].x), from_bits(rows[i].y), &result));
        const uint64_t bits = to_bits(result);
        const int both_nan = isnan(result) && isnan(from_bits(rows[i].expected));
        if (bits != rows[i].expected && !both_nan) {
            fprintf(stderr, "%s(%a, %a) = %a, pinned %a\n", rows[i].name, from_bits(rows[i].x),
                    from_bits(rows[i].y), result, from_bits(rows[i].expected));
            return EXIT_FAILURE;
        }
    }
    annex_f();
    return 0;
}
