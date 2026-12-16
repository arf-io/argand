/* Included by web_host.c. Outside the test build these are static, so the
 * installed archive exports no crypto symbols. */
#include "web_host_internal.h"

#ifdef ARGAND_WEB_HOST_TESTING
#define ARGAND_WEB_PRIVATE
#else
#define ARGAND_WEB_PRIVATE static
#endif

#include <string.h>

typedef struct Sha1 {
    uint32_t state[5];
    uint64_t length;
    unsigned char block[64];
    size_t used;
} Sha1;

static uint32_t rotate(uint32_t value, unsigned bits)
{
    return (value << bits) | (value >> (32u - bits));
}

static void sha1_block(Sha1 *sha, const unsigned char *block)
{
    uint32_t w[80];
    for (unsigned i = 0; i < 16; ++i)
        w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
               (uint32_t)block[i * 4 + 2] << 8 | block[i * 4 + 3];
    for (unsigned i = 16; i < 80; ++i) w[i] = rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = sha->state[0], b = sha->state[1], c = sha->state[2], d = sha->state[3], e = sha->state[4];
    for (unsigned i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999u; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; }
        else { f = b ^ c ^ d; k = 0xca62c1d6u; }
        const uint32_t t = rotate(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rotate(b, 30); b = a; a = t;
    }
    sha->state[0] += a; sha->state[1] += b; sha->state[2] += c; sha->state[3] += d; sha->state[4] += e;
}

static void sha1_start(Sha1 *sha)
{
    static const uint32_t initial[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
    memcpy(sha->state, initial, sizeof initial);
    sha->length = 0;
    sha->used = 0;
}

static void sha1_add(Sha1 *sha, const void *data, size_t count)
{
    const unsigned char *bytes = data;
    sha->length += (uint64_t)count;
    while (count) {
        const size_t take = count < 64 - sha->used ? count : 64 - sha->used;
        memcpy(sha->block + sha->used, bytes, take);
        sha->used += take;
        bytes += take;
        count -= take;
        if (sha->used == 64) {
            sha1_block(sha, sha->block);
            sha->used = 0;
        }
    }
}

static void sha1_finish(Sha1 *sha, unsigned char digest[20])
{
    const uint64_t bits = sha->length * 8u;
    const unsigned char one = 0x80, zero = 0;
    sha1_add(sha, &one, 1);
    while (sha->used != 56) sha1_add(sha, &zero, 1);
    unsigned char tail[8];
    for (unsigned i = 0; i < 8; ++i) tail[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha1_add(sha, tail, 8);
    for (unsigned i = 0; i < 5; ++i) {
        digest[i * 4] = (unsigned char)(sha->state[i] >> 24);
        digest[i * 4 + 1] = (unsigned char)(sha->state[i] >> 16);
        digest[i * 4 + 2] = (unsigned char)(sha->state[i] >> 8);
        digest[i * 4 + 3] = (unsigned char)sha->state[i];
    }
}

ARGAND_WEB_PRIVATE void argand_web_sha1(const void *data, size_t count, unsigned char digest[20])
{
    Sha1 sha;
    sha1_start(&sha);
    sha1_add(&sha, data, count);
    sha1_finish(&sha, digest);
}

ARGAND_WEB_PRIVATE void argand_web_hmac_sha1(const unsigned char *key, size_t key_count, const void *data, size_t count,
                                             unsigned char digest[20])
{
    unsigned char block[64] = {0}, pad[64], inner[20];
    if (key_count > 64) argand_web_sha1(key, key_count, block);
    else memcpy(block, key, key_count);
    Sha1 sha;
    for (unsigned i = 0; i < 64; ++i) pad[i] = block[i] ^ 0x36u;
    sha1_start(&sha);
    sha1_add(&sha, pad, 64);
    sha1_add(&sha, data, count);
    sha1_finish(&sha, inner);
    for (unsigned i = 0; i < 64; ++i) pad[i] = block[i] ^ 0x5cu;
    sha1_start(&sha);
    sha1_add(&sha, pad, 64);
    sha1_add(&sha, inner, 20);
    sha1_finish(&sha, digest);
    memset(block, 0, sizeof block);
    memset(pad, 0, sizeof pad);
}

ARGAND_WEB_PRIVATE size_t argand_web_base64(const unsigned char *data, size_t count, char *out)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < count; i += 3) {
        const uint32_t v = (uint32_t)data[i] << 16 | (i + 1 < count ? (uint32_t)data[i + 1] << 8 : 0) |
                           (i + 2 < count ? data[i + 2] : 0);
        out[o++] = alphabet[v >> 18 & 63];
        out[o++] = alphabet[v >> 12 & 63];
        out[o++] = i + 1 < count ? alphabet[v >> 6 & 63] : '=';
        out[o++] = i + 2 < count ? alphabet[v & 63] : '=';
    }
    out[o] = 0;
    return o;
}
