/* Keys chosen to defeat a hash of object keys: on the reader's former key table (FNV-1a over the code points of a
 * key, a slot from the low 20 bits) every one of them landed in one chain, and 100,000 of them took 29.5 s. Each key
 * is three 4-character blocks, each block taking the low 20 bits of that hash back to where they started. The reader
 * no longer hashes keys; tests read these to show that no choice of keys makes it slow. Deterministic. */
#ifndef ARGAND_TEST_COLLIDING_KEYS_H
#define ARGAND_TEST_COLLIDING_KEYS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Writes up to want members ",\"KEY\":1" (each 17 bytes) into out, which holds at least 17 * want + 1 bytes; returns
 * how many it wrote. */
static size_t colliding_keys(char *out, size_t want)
{
    static const char alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.,:;!?#$%&()*+<=>@[]^{|}~ ";
    const uint64_t prime = 1099511628211u, start = 1469598103934665603u, low = (1u << 20) - 1;
    const int n = (int)strlen(alphabet);
    static char blocks[400][5];
    int found = 0;
    for (int a = 0; a < n && found < 400; ++a)
        for (int b = 0; b < n && found < 400; ++b)
            for (int c = 0; c < n && found < 400; ++c)
                for (int d = 0; d < n && found < 400; ++d) {
                    uint64_t h = start;
                    h = (h ^ (unsigned char)alphabet[a]) * prime;
                    h = (h ^ (unsigned char)alphabet[b]) * prime;
                    h = (h ^ (unsigned char)alphabet[c]) * prime;
                    h = (h ^ (unsigned char)alphabet[d]) * prime;
                    if ((h & low) == (start & low)) {
                        const char block[5] = {alphabet[a], alphabet[b], alphabet[c], alphabet[d], 0};
                        memcpy(blocks[found++], block, 5);
                    }
                }
    size_t made = 0, at = 0;
    for (int i = 0; i < found && made < want; ++i)
        for (int j = 0; j < found && made < want; ++j)
            for (int k = 0; k < found && made < want; ++k, ++made)
                at += (size_t)snprintf(out + at, 18, ",\"%s%s%s\":1", blocks[i], blocks[j], blocks[k]); /* 17 bytes a key */
    out[at] = 0;
    return made;
}

#endif
