#include <argand/json.h>

#include <string.h>

/* Bounded exact rational conversion. Binary64 midpoints have at most 768
 * significant decimal digits. Retain 800 significant digits plus a sticky
 * tail; leading zeros and decimal exponents adjust scale without growing
 * scratch. Magnitudes above 1e100 are rejected. */
#define WORDS 160
#define SIGNIFICANT_DIGITS 800
typedef struct Big { int count; uint32_t words[WORDS]; } Big;

static void normalize(Big *a) { while (a->count && a->words[a->count - 1] == 0) a->count--; }

static bool multiply(Big *a, unsigned factor, unsigned add)
{
    uint64_t carry = add;
    for (int i = 0; i < a->count; i++) {
        const uint64_t v = (uint64_t)a->words[i] * factor + carry;
        a->words[i] = (uint32_t)v;
        carry = v >> 32;
    }
    if (carry) {
        if (a->count >= WORDS) return false;
        a->words[a->count++] = (uint32_t)carry;
    }
    return true;
}

static bool shift(const Big *a, int bits, Big *out)
{
    if (bits < 0) return false;
    memset(out, 0, sizeof *out);
    if (!a->count) return true;
    const int word = bits / 32, part = bits % 32;
    if (a->count + word + (part != 0) > WORDS) return false;
    for (int i = 0; i < a->count; i++) {
        const uint64_t v = (uint64_t)a->words[i] << part;
        out->words[i + word] |= (uint32_t)v;
        if (part) out->words[i + word + 1] |= (uint32_t)(v >> 32);
    }
    out->count = a->count + word + (part != 0);
    normalize(out);
    return true;
}

static int compare(const Big *a, const Big *b)
{
    if (a->count != b->count) return a->count > b->count ? 1 : -1;
    for (int i = a->count - 1; i >= 0; i--)
        if (a->words[i] != b->words[i]) return a->words[i] > b->words[i] ? 1 : -1;
    return 0;
}

static void subtract(Big *a, const Big *b)
{
    uint64_t borrow = 0;
    for (int i = 0; i < a->count; i++) {
        const uint64_t right = (i < b->count ? (uint64_t)b->words[i] : 0) + borrow, left = a->words[i];
        a->words[i] = (uint32_t)(left - right);
        borrow = left < right;
    }
    normalize(a);
}

static int bit_length(const Big *a)
{
    if (!a->count) return 0;
    uint32_t top = a->words[a->count - 1];
    int bits = 0;
    while (top) { bits++; top >>= 1; }
    return (a->count - 1) * 32 + bits;
}

static ArgandResult store(uint64_t bits, double *out)
{
    double v;
    memcpy(&v, &bits, sizeof v);
    *out = v;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_json_decimal(ArgandByteView spelling, double *out)
{
    const char *text = spelling.data;
    const size_t length = spelling.count;
    if (!text || !out || length < 1 || length > 0x7fffffff) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const Big zero;
    Big numerator = zero, denominator = zero, scaled, divisor, temp;
    denominator.count = 1;
    denominator.words[0] = 1;
    size_t pos = 0;
    int negative = 0, fraction = 0, sticky = 0, significant = 0, discarded = 0, integers = 0;
    if (text[pos] == '-') { negative = 1; pos++; }
    while (pos < length && text[pos] >= '0' && text[pos] <= '9') {
        const unsigned digit = (unsigned)(text[pos++] - '0');
        integers++;
        if (!significant && !digit) continue;
        if (significant < SIGNIFICANT_DIGITS) {
            if (!multiply(&numerator, 10, digit)) return ARGAND_RESULT_OUT_OF_RANGE;
            significant++;
        } else { discarded++; if (digit) sticky = 1; }
    }
    if (!integers) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (pos < length && text[pos] == '.') {
        pos++;
        int digits = 0;
        while (pos < length && text[pos] >= '0' && text[pos] <= '9') {
            const unsigned digit = (unsigned)(text[pos++] - '0');
            digits++;
            fraction++;
            if (!significant && !digit) continue;
            if (significant < SIGNIFICANT_DIGITS) {
                if (!multiply(&numerator, 10, digit)) return ARGAND_RESULT_OUT_OF_RANGE;
                significant++;
            } else { discarded++; if (digit) sticky = 1; }
        }
        if (!digits) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    int exponent = 0, exponent_negative = 0;
    if (pos < length && (text[pos] == 'e' || text[pos] == 'E')) {
        pos++;
        if (pos < length && (text[pos] == '-' || text[pos] == '+')) exponent_negative = text[pos++] == '-';
        int digits = 0;
        while (pos < length && text[pos] >= '0' && text[pos] <= '9') {
            digits++;
            const int digit = text[pos++] - '0';
            if (exponent < 1000000) { exponent = exponent * 10 + digit; if (exponent > 1000000) exponent = 1000000; }
        }
        if (!digits) return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    if (pos != length) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint64_t sign = negative ? 0x8000000000000000ull : 0;
    if (!fraction && !exponent && !discarded && numerator.count <= 2) {
        uint64_t integer = numerator.count ? numerator.words[0] : 0;
        if (numerator.count == 2) integer |= (uint64_t)numerator.words[1] << 32;
        if (integer <= 9007199254740992ull) {
            const double v = (double)integer;
            *out = negative ? -v : v;
            return ARGAND_RESULT_OK;
        }
    }
    if (!numerator.count) return store(sign, out);
    const int decimal_power = (exponent_negative ? -exponent : exponent) - fraction + discarded;
    const int order = decimal_power + significant - 1;
    if (order > 100) return ARGAND_RESULT_OUT_OF_RANGE;
    if (order < -400) return store(sign, out);
    for (int k = 0; k < (decimal_power < 0 ? -decimal_power : decimal_power); k++)
        if (!multiply(decimal_power < 0 ? &denominator : &numerator, 10, 0)) return ARGAND_RESULT_OUT_OF_RANGE;
    int power = bit_length(&numerator) - bit_length(&denominator);
    if (power >= 0) {
        if (!shift(&denominator, power, &temp)) return ARGAND_RESULT_OUT_OF_RANGE;
        if (compare(&numerator, &temp) < 0) power--;
    } else {
        if (!shift(&numerator, -power, &temp)) return ARGAND_RESULT_OUT_OF_RANGE;
        if (compare(&temp, &denominator) < 0) power--;
    }
    if (power < -1075) return store(sign, out);
    const int scale = power < -1022 ? 1074 : 52 - power;
    if (scale >= 0) {
        if (!shift(&numerator, scale, &scaled)) return ARGAND_RESULT_OUT_OF_RANGE;
        divisor = denominator;
    } else {
        scaled = numerator;
        if (!shift(&denominator, -scale, &divisor)) return ARGAND_RESULT_OUT_OF_RANGE;
    }
    uint64_t mantissa = 0;
    for (int bit = 52; bit >= 0; bit--) {
        if (!shift(&divisor, bit, &temp)) return ARGAND_RESULT_OUT_OF_RANGE;
        if (compare(&scaled, &temp) >= 0) { subtract(&scaled, &temp); mantissa |= 1ull << bit; }
    }
    if (!shift(&scaled, 1, &temp)) return ARGAND_RESULT_OUT_OF_RANGE;
    const int rounding = compare(&temp, &divisor);
    if (rounding > 0 || (rounding == 0 && (sticky || (mantissa & 1)))) mantissa++;
    uint64_t bits;
    if (power < -1022) bits = mantissa;
    else {
        if (mantissa == (1ull << 53)) { mantissa >>= 1; power++; }
        if (power > 1023) return ARGAND_RESULT_OUT_OF_RANGE;
        bits = ((uint64_t)(power + 1023) << 52) | (mantissa - (1ull << 52));
    }
    bits |= sign;
    double value;
    memcpy(&value, &bits, sizeof value);
    if (!(value >= -1e100 && value <= 1e100)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = value;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_json_number_format(double value, char *out, size_t cap, size_t *length)
{
    if (!out || cap < 2) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!(value >= -1e100 && value <= 1e100)) return ARGAND_RESULT_OUT_OF_RANGE;
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    const int negative = (int)(bits >> 63), exponent = (int)((bits >> 52) & 2047);
    uint64_t mantissa = bits & 0xfffffffffffffull;
    if (exponent) mantissa |= 1ull << 52;
    if (!mantissa) {
        const char *z = negative ? "-0.0" : "0";
        const size_t n = negative ? 4 : 1;
        if (cap <= n) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
        memcpy(out, z, n + 1);
        if (length) *length = n;
        return ARGAND_RESULT_OK;
    }
    const int power = exponent ? exponent - 1023 - 52 : -1074;
    uint8_t digits[1200];
    int count = 0;
    while (mantissa) { digits[count++] = (uint8_t)(mantissa % 10); mantissa /= 10; }
    const int iterations = power < 0 ? -power : power;
    const unsigned factor = power < 0 ? 5 : 2;
    for (int k = 0; k < iterations; k++) {
        unsigned carry = 0;
        for (int i = 0; i < count; i++) {
            const unsigned next = digits[i] * factor + carry;
            digits[i] = (uint8_t)(next % 10);
            carry = next / 10;
        }
        while (carry) {
            if (count >= 1200) return ARGAND_RESULT_OUT_OF_RANGE;
            digits[count++] = (uint8_t)(carry % 10);
            carry /= 10;
        }
    }
    int fraction = power < 0 ? -power : 0;
    while (fraction && count > 1 && digits[0] == 0) { memmove(digits, digits + 1, (size_t)--count); fraction--; }
    const size_t size = (size_t)(negative + (fraction >= count ? 2 + fraction : count + (fraction > 0)));
    if (size >= cap) return ARGAND_RESULT_INSUFFICIENT_BUFFER;
    size_t at = 0;
    if (negative) out[at++] = '-';
    if (fraction >= count) {
        out[at++] = '0';
        out[at++] = '.';
        for (int k = 0; k < fraction - count; k++) out[at++] = '0';
    }
    for (int i = count - 1; i >= 0; i--) {
        out[at++] = (char)('0' + digits[i]);
        if (fraction > 0 && fraction < count && i == fraction) out[at++] = '.';
    }
    out[at] = 0;
    if (length) *length = at;
    return ARGAND_RESULT_OK;
}
