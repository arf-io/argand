/* SPDX-License-Identifier: GPL-2.0-only OR Apache-2.0 */
/* The only thing the integer core takes from its surroundings: the integer
 * types. The kernel builds with -nostdinc and has no <stdint.h>; everything
 * else has it. Replace this file, not the core, to move the core elsewhere. */
#ifndef ARGAND_INTEGER_PORT_H
#define ARGAND_INTEGER_PORT_H

#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/stddef.h>
#include <linux/limits.h>
/* <stdint.h>'s constants, by the kernel's names where it has none. */
#ifndef INT64_C
#define INT64_C(c) c##LL
#define UINT64_C(c) c##ULL
#define UINT32_C(c) c##U
#endif
#ifndef INT64_MAX
#define INT64_MAX S64_MAX
#endif
#ifndef INT64_MIN
#define INT64_MIN S64_MIN
#endif
#else
#include <stddef.h>
#include <stdint.h>
#endif

/* The core divides 64-bit numbers. A 32-bit target would call a helper the
 * freestanding builds do not have. */
_Static_assert(sizeof(void *) == 8, "the integer core is for 64-bit targets");

#endif
