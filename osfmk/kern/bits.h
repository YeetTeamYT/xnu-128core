/*
 * Copyright (c) 2015-2016 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 *
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 *
 * Bit manipulation functions
 */

#ifndef __BITS_H__
#define __BITS_H__

#ifdef KERNEL
#include <kern/assert.h>
#include <kern/kalloc.h>
#else
#include <assert.h>
#include <stdlib.h>
#define kalloc_data(x, y) malloc(x)
#define kfree_data(x, y) free(x)
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>

#ifndef __DARWIN_UINT
typedef unsigned int                    uint;
#define __DARWIN_UINT
#endif

#define BIT(b)                          (1ULL << (b))
#define BIT128(b)                       (((unsigned __int128)1) << (b))

#define mask(width)                     (width >= 64 ? -1ULL : (BIT(width) - 1))
#define extract(x, shift, width)        ((((uint64_t)(x)) >> (shift)) & mask(width))
#define bits(x, hi, lo)                 extract((x), (lo), (hi) - (lo) + 1)

/*
 * These bit helpers are used with both 64-bit bitmap_t values and the 128-bit
 * cpumap_t type.  Derive the mask width from the type of the object being
 * manipulated so that bits >= 64 work correctly for cpumap_t.
 */
inline static uint64_t
__bit_mask_u64(uint b)
{
	return b < 64 ? (1ULL << b) : 0;
}

inline static unsigned __int128
__bit_mask_u128(uint b)
{
	return b < 128 ? (((unsigned __int128)1) << b) : 0;
}

#ifdef __cplusplus
#define __bit_mask_for(x, b)            ((__typeof__(x))1 << (b))
#define __bit_value_for(x, e)           ((__typeof__(x))(!!(e)))
#else
#define __bit_mask_for(x, b) _Generic((x), \
	unsigned __int128: __bit_mask_u128(b), \
	default: __bit_mask_u64(b))
#define __bit_value_for(x, e) _Generic((x), \
	unsigned __int128: ((unsigned __int128)(!!(e))), \
	default: ((uint64_t)(!!(e))))
#endif
#define bit_assign(x, b, e)             ((x) = (((x) & ~__bit_mask_for(x, b))) | (__bit_value_for(x, e) << (b)))
#define bit_set(x, b)                   ((x) |= __bit_mask_for(x, b))
#define bit_clear(x, b)                 ((x) &= ~__bit_mask_for(x, b))
#define bit_test(x, b)                  ((bool)((x) & __bit_mask_for(x, b)))

/* Non-atomically clear the bit and returns whether the bit value was changed */
#define bit_clear_if_set(bitmap, bit) \
({ \
	int _n = (bit); \
	__auto_type _map = &(bitmap); \
	bool _bit_is_set = bit_test(*_map, _n); \
	bit_clear(*_map, _n); \
	_bit_is_set; \
})

/* Non-atomically set the bit and returns whether the bit value was changed */
#define bit_set_if_clear(bitmap, bit) \
({ \
	int _n = (bit); \
	__auto_type _map = &(bitmap); \
	bool _bit_is_set = bit_test(*_map, _n); \
	bit_set(*_map, _n); \
	!_bit_is_set; \
})

/*
 * Note on bit indexing: bit indices are offsets from the least significant bit.
 * So the bit at index `i` would be found by `1 & (bitmap >> i)`.
 */

inline static uint64_t
__bit_ror64_u64(uint64_t bitmap, uint n)
{
	return __builtin_rotateright64(bitmap, n);
}

inline static unsigned __int128
__bit_ror64_u128(unsigned __int128 bitmap, uint n)
{
	n &= 127;
	return n ? (bitmap >> n) | (bitmap << (128 - n)) : bitmap;
}

inline static uint64_t
__bit_rol64_u64(uint64_t bitmap, uint n)
{
	return __builtin_rotateleft64(bitmap, n);
}

inline static unsigned __int128
__bit_rol64_u128(unsigned __int128 bitmap, uint n)
{
	n &= 127;
	return n ? (bitmap << n) | (bitmap >> (128 - n)) : bitmap;
}

inline static int
__bit_first_u64(uint64_t bitmap)
{
	return 63 - __builtin_clzg(bitmap, 64);
}

inline static int
__bit_first_u128(unsigned __int128 bitmap)
{
	if (bitmap == 0) {
		return -1;
	}
	uint64_t hi = (uint64_t)(bitmap >> 64);
	if (hi != 0) {
		return 127 - __builtin_clzll(hi);
	}
	return 63 - __builtin_clzll((uint64_t)bitmap);
}

inline static int
__bit_next_u64(uint64_t bitmap, int previous_bit)
{
	uint64_t mask = previous_bit ? mask(previous_bit) : ~0ULL;

	return __bit_first_u64(bitmap & mask);
}

inline static int
__bit_next_u128(unsigned __int128 bitmap, int previous_bit)
{
	if (previous_bit <= 0) {
		return -1;
	}
	unsigned __int128 mask = (previous_bit >= 128) ?
	    ~(unsigned __int128)0 : ((((unsigned __int128)1) << previous_bit) - 1);

	return __bit_first_u128(bitmap & mask);
}

inline static int
__lsb_first_u64(uint64_t bitmap)
{
	return __builtin_ctzg(bitmap, -1);
}

inline static int
__lsb_first_u128(unsigned __int128 bitmap)
{
	uint64_t lo = (uint64_t)bitmap;
	if (lo != 0) {
		return __builtin_ctzll(lo);
	}
	uint64_t hi = (uint64_t)(bitmap >> 64);
	if (hi != 0) {
		return 64 + __builtin_ctzll(hi);
	}
	return -1;
}

inline static int
__lsb_next_u64(uint64_t bitmap, int previous_bit)
{
	uint64_t mask = mask(previous_bit + 1);

	return __lsb_first_u64(bitmap & ~mask);
}

inline static int
__lsb_next_u128(unsigned __int128 bitmap, int previous_bit)
{
	if (previous_bit < 0) {
		return __lsb_first_u128(bitmap);
	}
	if (previous_bit >= 127) {
		return -1;
	}
	unsigned __int128 mask = (((unsigned __int128)1) << (previous_bit + 1)) - 1;

	return __lsb_first_u128(bitmap & ~mask);
}

inline static int
__bit_count_u64(uint64_t x)
{
	return __builtin_popcountll(x);
}

inline static int
__bit_count_u128(unsigned __int128 x)
{
	return __builtin_popcountll((uint64_t)x) +
	       __builtin_popcountll((uint64_t)(x >> 64));
}

inline static int
__bit_ceiling_u64(uint64_t n)
{
	if (n == 0) {
		return -1;
	}
	return __bit_first_u64(n - 1) + 1;
}

inline static int
__bit_ceiling_u128(unsigned __int128 n)
{
	if (n == 0) {
		return -1;
	}
	return __bit_first_u128(n - 1) + 1;
}

#ifdef __cplusplus
/*
 * Kernel C++ code uses the 64-bit variants; C code dispatches to the 128-bit
 * variants for cpumap_t via _Generic below.
 */
inline static uint64_t
bit_ror64(uint64_t bitmap, uint n)
{
	return __bit_ror64_u64(bitmap, n);
}

inline static uint64_t
bit_rol64(uint64_t bitmap, uint n)
{
	return __bit_rol64_u64(bitmap, n);
}

inline static int
bit_first(uint64_t bitmap)
{
	return __bit_first_u64(bitmap);
}

inline static int
bit_next(uint64_t bitmap, int previous_bit)
{
	if (previous_bit == 0) {
		return -1;
	}
	return __bit_next_u64(bitmap, previous_bit);
}

inline static int
lsb_first(uint64_t bitmap)
{
	return __lsb_first_u64(bitmap);
}

inline static int
lsb_next(uint64_t bitmap, int previous_bit)
{
	return __lsb_next_u64(bitmap, previous_bit);
}

inline static int
bit_count(uint64_t x)
{
	return __bit_count_u64(x);
}

inline static int
bit_floor(uint64_t n)
{
	return __bit_first_u64(n);
}

inline static int
bit_ceiling(uint64_t n)
{
	return __bit_ceiling_u64(n);
}
#else /* __cplusplus */
#define bit_ror64(x, n) _Generic((x), \
	unsigned __int128: __bit_ror64_u128, \
	default: __bit_ror64_u64)((x), (n))
#define bit_rol64(x, n) _Generic((x), \
	unsigned __int128: __bit_rol64_u128, \
	default: __bit_rol64_u64)((x), (n))

/* Returns the most significant '1' bit that is less significant than previous_bit,
 * or -1 if no such bit exists.
 */
#define bit_next(x, previous_bit) _Generic((x), \
	unsigned __int128: __bit_next_u128, \
	default: __bit_next_u64)((x), (previous_bit))

#define bit_first(x) _Generic((x), \
	unsigned __int128: __bit_first_u128, \
	default: __bit_first_u64)((x))

#define lsb_first(x) _Generic((x), \
	unsigned __int128: __lsb_first_u128, \
	default: __lsb_first_u64)((x))

#define lsb_next(x, previous_bit) _Generic((x), \
	unsigned __int128: __lsb_next_u128, \
	default: __lsb_next_u64)((x), (previous_bit))

#define bit_count(x) _Generic((x), \
	unsigned __int128: __bit_count_u128, \
	default: __bit_count_u64)((x))

/* Return the highest power of 2 that is <= n, or -1 if n == 0 */
#define bit_floor(n) bit_first(n)

#define bit_ceiling(n) _Generic((n), \
	unsigned __int128: __bit_ceiling_u128, \
	default: __bit_ceiling_u64)((n))
#endif /* __cplusplus */

/* If n is a power of 2, bit_log2(n) == bit_floor(n) == bit_ceiling(n) */
#define bit_log2(n)             bit_floor((uint64_t)(n))

typedef uint64_t                bitmap_t;


inline static bool
atomic_bit_set(_Atomic bitmap_t *__single map, int n, int mem_order)
{
	bitmap_t prev;
	prev = __c11_atomic_fetch_or(map, BIT(n), mem_order);
	return bit_test(prev, n);
}

inline static bool
atomic_bit_clear(_Atomic bitmap_t *__single map, int n, int mem_order)
{
	bitmap_t prev;
	prev = __c11_atomic_fetch_and(map, ~BIT(n), mem_order);
	return bit_test(prev, n);
}


#define BITMAP_LEN(n)   (((uint)(n) + 63) >> 6)         /* Round to 64bit bitmap_t */
#define BITMAP_SIZE(n)  (size_t)(BITMAP_LEN(n) << 3)            /* Round to 64bit bitmap_t, then convert to bytes */
#define bitmap_bit(n)   bits(n, 5, 0)
#define bitmap_index(n) bits(n, 63, 6)

inline static bitmap_t * __header_indexable
bitmap_zero(bitmap_t *__header_indexable map, uint nbits)
{
	memset((void *)map, 0, BITMAP_SIZE(nbits));
	return map;
}

inline static bitmap_t *__header_indexable
bitmap_full(bitmap_t *__header_indexable map, uint nbits)
{
	uint i;

	for (i = 0; i < bitmap_index(nbits - 1); i++) {
		map[i] = ~((uint64_t)0);
	}

	uint nbits_filled = i * 64;

	if (nbits > nbits_filled) {
		map[i] = mask(nbits - nbits_filled);
	}

	return map;
}

inline static bool
bitmap_is_empty(bitmap_t *__header_indexable map, uint nbits)
{
	for (uint i = 0; i < BITMAP_LEN(nbits); i++) {
		if (map[i]) {
			return false;
		}
	}

	return true;
}

inline static bool
bitmap_is_full(bitmap_t *__header_indexable map, uint nbits)
{
	uint i;

	for (i = 0; i < bitmap_index(nbits - 1); i++) {
		if (map[i] != ~((uint64_t)0)) {
			return false;
		}
	}

	uint nbits_filled = i * 64;

	if (nbits > nbits_filled) {
		return map[i] == mask(nbits - nbits_filled);
	}

	return true;
}

inline static bitmap_t *__header_indexable
bitmap_alloc(uint nbits)
{
	assert(nbits > 0);
	return (bitmap_t *)kalloc_data(BITMAP_SIZE(nbits), Z_WAITOK_ZERO);
}

inline static void
bitmap_free(bitmap_t *map, uint nbits)
{
	assert(nbits > 0);
	kfree_data(map, BITMAP_SIZE(nbits));
}

inline static void
bitmap_set(bitmap_t *__header_indexable map, uint n)
{
	bit_set(map[bitmap_index(n)], bitmap_bit(n));
}

inline static void
bitmap_clear(bitmap_t *__header_indexable map, uint n)
{
	bit_clear(map[bitmap_index(n)], bitmap_bit(n));
}

inline static bool
atomic_bitmap_set(_Atomic bitmap_t *__header_indexable map, uint n, int mem_order)
{
	return atomic_bit_set(&map[bitmap_index(n)], bitmap_bit(n), mem_order);
}

inline static bool
atomic_bitmap_clear(_Atomic bitmap_t *__header_indexable map, uint n, int mem_order)
{
	return atomic_bit_clear(&map[bitmap_index(n)], bitmap_bit(n), mem_order);
}

inline static bool
bitmap_test(const bitmap_t *__header_indexable map, uint n)
{
	return bit_test(map[bitmap_index(n)], bitmap_bit(n));
}

inline static int
bitmap_first(bitmap_t *__header_indexable map, uint nbits)
{
	for (int i = (int)bitmap_index(nbits - 1); i >= 0; i--) {
		if (map[i] == 0) {
			continue;
		}
		return (i << 6) + bit_first(map[i]);
	}

	return -1;
}

inline static void
bitmap_not(
	bitmap_t       *__header_indexable out,
	const bitmap_t *__header_indexable in,
	uint                               nbits)
{
	uint i;

	for (i = 0; i < bitmap_index(nbits - 1); i++) {
		out[i] = ~in[i];
	}

	uint nbits_complete = i * 64;

	if (nbits > nbits_complete) {
		out[i] = ~in[i] & mask(nbits - nbits_complete);
	}
}

inline static void
bitmap_and(
	bitmap_t       *__header_indexable out,
	const bitmap_t *__header_indexable in1,
	const bitmap_t *__header_indexable in2,
	uint                               nbits)
{
	for (uint i = 0; i <= bitmap_index(nbits - 1); i++) {
		out[i] = in1[i] & in2[i];
	}
}

inline static void
bitmap_and_not(
	bitmap_t       *__header_indexable out,
	const bitmap_t *__header_indexable in1,
	const bitmap_t *__header_indexable in2,
	uint                               nbits)
{
	uint i;

	for (i = 0; i <= bitmap_index(nbits - 1); i++) {
		out[i] = in1[i] & ~in2[i];
	}
}

inline static void
bitmap_or(
	bitmap_t       *__header_indexable out,
	const bitmap_t *__header_indexable in1,
	const bitmap_t *__header_indexable in2,
	uint                        nbits)
{
	for (uint i = 0; i <= bitmap_index(nbits - 1); i++) {
		out[i] = in1[i] | in2[i];
	}
}

inline static bool
bitmap_equal(
	const bitmap_t *__header_indexable in1,
	const bitmap_t *__header_indexable in2,
	uint                               nbits)
{
	for (uint i = 0; i <= bitmap_index(nbits - 1); i++) {
		if (in1[i] != in2[i]) {
			return false;
		}
	}

	return true;
}

inline static int
bitmap_and_not_mask_first(
	bitmap_t       *__header_indexable map,
	const bitmap_t *__header_indexable mask,
	uint                               nbits)
{
	for (int i = (int)bitmap_index(nbits - 1); i >= 0; i--) {
		if ((map[i] & ~mask[i]) == 0) {
			continue;
		}
		return (i << 6) + bit_first(map[i] & ~mask[i]);
	}

	return -1;
}

inline static int
bitmap_lsb_first(const bitmap_t *__header_indexable map, uint nbits)
{
	for (uint i = 0; i <= bitmap_index(nbits - 1); i++) {
		if (map[i] == 0) {
			continue;
		}
		return (int)((i << 6) + (uint32_t)lsb_first(map[i]));
	}

	return -1;
}

inline static int
bitmap_next(const bitmap_t *__header_indexable map, uint prev)
{
	if (prev == 0) {
		return -1;
	}

	int64_t i = bitmap_index(prev - 1);
	int res = __bit_next_u64(map[i], bits(prev, 5, 0));
	if (res >= 0) {
		return (int)(res + (i << 6));
	}

	for (i = i - 1; i >= 0; i--) {
		if (map[i] == 0) {
			continue;
		}
		return (int)((i << 6) + bit_first(map[i]));
	}

	return -1;
}

inline static int
bitmap_lsb_next(const bitmap_t *__header_indexable map, uint nbits, uint prev)
{
	if ((prev + 1) >= nbits) {
		return -1;
	}

	uint64_t i = bitmap_index(prev + 1);
	uint b = bits((prev + 1), 5, 0) - 1;
	int32_t res = lsb_next((uint64_t)map[i], (int)b);
	if (res >= 0) {
		return (int)((uint64_t)res + (i << 6));
	}

	for (i = i + 1; i <= bitmap_index(nbits - 1); i++) {
		if (map[i] == 0) {
			continue;
		}
		return (int)((i << 6) + (uint64_t)lsb_first(map[i]));
	}

	return -1;
}

#endif
