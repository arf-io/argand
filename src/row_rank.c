#include "row_rank.h"

#include <string.h>

static int rank_text(ArgandByteView a, ArgandByteView b)
{
    const size_t count = a.count < b.count ? a.count : b.count;
    const int compared = count ? memcmp(a.data, b.data, count) : 0;
    if (compared) return compared;
    return (a.count > b.count) - (a.count < b.count);
}

static int rank_ascending(const void *left, const void *right)
{
    const ArgandRank *a = left, *b = right;
    const int order = rank_text(a->key, b->key);
    return order ? order : (a->row > b->row) - (a->row < b->row);
}

static int rank_descending(const void *left, const void *right)
{
    const ArgandRank *a = left, *b = right;
    const int order = rank_text(b->key, a->key);
    return order ? order : (a->row > b->row) - (a->row < b->row);
}

/* The bytes of a sign for money at `at`: a dollar, U+00A2 to U+00A5, or the block of currency signs. */
static size_t money(ArgandByteView text, size_t at)
{
    if (at >= text.count) return 0;      /* an empty cell may have no bytes to point at */
    const unsigned char *p = (const unsigned char *)text.data + at;
    const size_t left = text.count - at;
    if (left && *p == '$') return 1;
    if (left > 1 && p[0] == 0xc2 && p[1] >= 0xa2 && p[1] <= 0xa5) return 2;
    return left > 2 && p[0] == 0xe2 && ((p[1] == 0x82 && p[2] >= 0xa0) || (p[1] == 0x83 && p[2] <= 0x8f)) ? 3 : 0;
}

/* The number that a whole cell holds, for rank. False when it holds something else. */
static bool read_number(ArgandByteView text, ArgandRank *rank)
{
    const char *s = text.data;
    size_t end = text.count, at = 0;
    while (end && s[end - 1] == ' ') --end;
    const bool percent = end && s[end - 1] == '%';
    end -= percent;
    while (end && s[end - 1] == ' ') --end;
    while (at < end && s[at] == ' ') ++at;
    text.count = end;
    bool minus = false;
    if (at < end && (s[at] == '-' || s[at] == '+')) minus = s[at++] == '-';
    else if (end - at > 2 && !memcmp(s + at, "\xe2\x88\x92", 3)) { minus = true; at += 3; }
    at += money(text, at);
    while (at < end && s[at] == ' ') ++at;
    size_t digits = 0, run = 0, commas = 0, first = end;
    int64_t magnitude = percent ? -2 : 0;
    for (; at < end && (argand_rank_digit(s[at]) || s[at] == ','); ++at) {
        if (s[at] == ',') {
            if (commas ? run != 3 : !run || run > 3) return false;
            ++commas;
            run = 0;
            continue;
        }
        ++digits;
        ++run;
        if (first == end && s[at] != '0') first = at;
        magnitude += first != end;
    }
    if (commas && run != 3) return false;
    if (at < end && s[at] == '.')
        for (++at; at < end && argand_rank_digit(s[at]); ++at) {
            ++digits;
            if (first == end && s[at] != '0') first = at;
            magnitude -= first == end;
        }
    if (!digits) return false;
    const size_t last = at;
    if (at < end && (s[at] == 'e' || s[at] == 'E')) {
        const bool down = ++at < end && s[at] == '-';
        at += at < end && (s[at] == '-' || s[at] == '+');
        if (at == end) return false;
        int64_t exponent = 0;
        for (; at < end && argand_rank_digit(s[at]); ++at)
            if (exponent < INT64_C(1000000000000)) exponent = exponent * 10 + (s[at] - '0');
        magnitude += down ? -exponent : exponent;
    }
    if (at != end) return false;
    rank->number = true;
    rank->sign = first == end ? 0 : minus ? -1 : 1;
    rank->magnitude = magnitude;
    rank->key = first == end ? (ArgandByteView){0} : (ArgandByteView){s + first, last - first};
    return true;
}

/* The next digit of a key, or zero past its end. */
static char next_digit(ArgandByteView key, size_t *at)
{
    while (*at < key.count && !argand_rank_digit(key.data[*at])) ++*at;
    return *at < key.count ? key.data[(*at)++] : '0';
}

static int compare_values(const ArgandRank *a, const ArgandRank *b)
{
    if (a->sign != b->sign) return a->sign < b->sign ? -1 : 1;
    if (!a->sign) return 0;
    int order = (a->magnitude > b->magnitude) - (a->magnitude < b->magnitude);
    for (size_t i = 0, k = 0; !order && (i < a->key.count || k < b->key.count);) {
        const char x = next_digit(a->key, &i), y = next_digit(b->key, &k);
        order = (x > y) - (x < y);
    }
    return a->sign * order;
}

/* Cells without a number come last whichever way the numbers run. */
static int rank_numbers(const ArgandRank *a, const ArgandRank *b, int way)
{
    if (a->number != b->number) return a->number ? -1 : 1;
    const int order = a->number ? way * compare_values(a, b) : 0;
    return order ? order : (a->row > b->row) - (a->row < b->row);
}

static int numbers_ascending(const void *left, const void *right) { return rank_numbers(left, right, 1); }
static int numbers_descending(const void *left, const void *right) { return rank_numbers(left, right, -1); }

ArgandByteView argand_rank_last_word(ArgandByteView text)
{
    while (text.count && text.data[text.count - 1] == ' ') --text.count;
    size_t at = text.count;
    while (at && text.data[at - 1] != ' ') --at;
    return at ? (ArgandByteView){text.data + at, text.count - at} : text;
}

ArgandRank argand_rank(ArgandByteView text, uint32_t row, ArgandRankBy by)
{
    if (by.last) text = argand_rank_last_word(text);
    ArgandRank rank = {.key = text, .row = row};
    if (by.names) {
        size_t at = 0;
        while (at < by.name_count && rank_text(by.names[at], text)) ++at;
        rank.number = at < by.name_count;
        rank.sign = 1;
        rank.magnitude = (int64_t)at;
        rank.key = (ArgandByteView){0};
    } else if (by.numeric) (void)read_number(text, &rank);
    return rank;
}

double argand_rank_value(const ArgandRank *rank)
{
    if (!rank->number || !rank->sign) return 0;
    uint64_t digits = 0;
    int64_t power = rank->magnitude;
    unsigned kept = 0;
    for (size_t i = 0; i < rank->key.count && kept < 17; ++i) {
        if (!argand_rank_digit(rank->key.data[i])) continue;
        digits = digits * 10 + (uint64_t)(rank->key.data[i] - '0');
        ++kept;
        --power;
    }
    double value = (double)digits;
    if (rank->magnitude > 100) value = 1e100;
    else if (rank->magnitude < -300) value = 0;
    else {
        /* Powers of ten up to 1e22 are exact. */
        double scale = 1;
        int64_t left = power < 0 ? -power : power;
        for (; left >= 22; left -= 22) value = power < 0 ? value / 1e22 : value * 1e22;
        for (; left; --left) scale *= 10;
        value = power < 0 ? value / scale : value * scale;
    }
    return rank->sign * value;
}

ArgandRankOrder argand_rank_order(ArgandRankBy by, bool descending)
{
    if (by.numeric || by.names) return descending ? numbers_descending : numbers_ascending;
    return descending ? rank_descending : rank_ascending;
}
