/*
   +----------------------------------------------------------------------+
   | Zend OPcache                                                         |
   +----------------------------------------------------------------------+
   | Copyright (c) 1998-2018 The PHP Group                                |
   +----------------------------------------------------------------------+
   | This source file is subject to version 3.01 of the PHP license,      |
   | that is bundled with this package in the file LICENSE, and is        |
   | available through the world-wide-web at the following url:           |
   | http://www.php.net/license/3_01.txt                                  |
   | If you did not receive a copy of the PHP license and are unable to   |
   | obtain it through the world-wide-web, please send a note to          |
   | license@php.net so we can mail you a copy immediately.               |
   +----------------------------------------------------------------------+
   | Authors: Andi Gutmans <andi@zend.com>                                |
   |          Zeev Suraski <zeev@zend.com>                                |
   |          Stanislav Malyshev <stas@zend.com>                          |
   |          Dmitry Stogov <dmitry@zend.com>                             |
   +----------------------------------------------------------------------+
*/

#ifndef ZEND_ACCELERATOR_HASH_H
#define ZEND_ACCELERATOR_HASH_H

#include "zend.h"
#include <stdint.h>

/* PHP < 8.2 has no zend_atomic.h */
#if defined(__clang__) || ZEND_GCC_VERSION >= 4007
# define ZEND_ATOMIC_FENCE_RELEASE() __atomic_thread_fence(__ATOMIC_RELEASE)
# define ZEND_ATOMIC_FENCE_ACQUIRE() __atomic_thread_fence(__ATOMIC_ACQUIRE)
#elif defined(__GNUC__)
# define ZEND_ATOMIC_FENCE_RELEASE() __sync_synchronize()
# define ZEND_ATOMIC_FENCE_ACQUIRE() __sync_synchronize()
#elif defined(ZEND_WIN32)
# define ZEND_ATOMIC_FENCE_RELEASE() MemoryBarrier()
# define ZEND_ATOMIC_FENCE_ACQUIRE() MemoryBarrier()
#else
# define ZEND_ATOMIC_FENCE_RELEASE() ((void)0)
# define ZEND_ATOMIC_FENCE_ACQUIRE() ((void)0)
#endif

/* Naturally aligned machine-word atomics. Loads must not use a
 * read-modify-write operation: the storage may be mapped read-only. */
static zend_always_inline uintptr_t zend_atomic_load_acquire_uintptr(const uintptr_t *ptr)
{
#if defined(__clang__) || ZEND_GCC_VERSION >= 4007
	return __atomic_load_n(ptr, __ATOMIC_ACQUIRE);
#else
	uintptr_t value = *(const volatile uintptr_t *)ptr;
	ZEND_ATOMIC_FENCE_ACQUIRE();
	return value;
#endif
}

static zend_always_inline void zend_atomic_store_release_uintptr(uintptr_t *ptr, uintptr_t value)
{
#if defined(__clang__) || ZEND_GCC_VERSION >= 4007
	__atomic_store_n(ptr, value, __ATOMIC_RELEASE);
#else
	ZEND_ATOMIC_FENCE_RELEASE();
	*(volatile uintptr_t *)ptr = value;
#endif
}

/*
	zend_accel_hash - is a hash table allocated in shared memory and
	distributed across simultaneously running processes. The hash tables have
	fixed sizen selected during construction by zend_accel_hash_init(). All the
	hash entries are preallocated in the 'hash_entries' array. 'num_entries' is
	initialized by zero and grows when new data is added.
	zend_accel_hash_update() just takes the next entry from 'hash_entries'
	array and puts it into appropriate place of 'hash_table'.
	Hash collisions are resolved by separate chaining with linked lists,
	however, entries are still taken from the same 'hash_entries' array.
	'key' and 'data' passed to zend_accel_hash_update() must be already
	allocated in shared memory. Few keys may be resolved to the same data.
	using indirect entries, whose data is a tagged pointer to another entry.
	The pointer and its kind are published together because readers do not
	take the writer lock. Entries and scripts remain allocated until restart.
	zend_accel_hash_update() requires exclusive lock, however,
	zend_accel_hash_find() does not.
*/

typedef struct _zend_accel_hash_entry zend_accel_hash_entry;

struct _zend_accel_hash_entry {
	zend_ulong             hash_value;
	char                  *key;
	/* Immutable after the entry is published, until zend_accel_hash_clean()
	 * reuses all entries during an OPcache restart (when no readers remain). */
	zend_accel_hash_entry *next;
	/* Tagged pointer: bit 0 selects an indirect entry; otherwise a script. */
	uintptr_t              data;
	uint32_t               key_length;
};

#define ZEND_ACCEL_HASH_INDIRECT ((uintptr_t) 1)

static zend_always_inline zend_accel_hash_entry *zend_accel_hash_load_entry(const uintptr_t *ptr)
{
	return (zend_accel_hash_entry *)zend_atomic_load_acquire_uintptr(ptr);
}

static zend_always_inline void zend_accel_hash_store_entry(uintptr_t *ptr, zend_accel_hash_entry *value)
{
	zend_atomic_store_release_uintptr(ptr, (uintptr_t)value);
}

static zend_always_inline uintptr_t zend_accel_hash_load_data(const zend_accel_hash_entry *entry)
{
	return zend_atomic_load_acquire_uintptr(&entry->data);
}

static zend_always_inline void zend_accel_hash_store_data(zend_accel_hash_entry *entry, uintptr_t value)
{
	zend_atomic_store_release_uintptr(&entry->data, value);
}

static zend_always_inline zend_accel_hash_entry *zend_accel_hash_indirect_target(uintptr_t data)
{
	ZEND_ASSERT(data & ZEND_ACCEL_HASH_INDIRECT);
	return (zend_accel_hash_entry *)(data & ~ZEND_ACCEL_HASH_INDIRECT);
}

/* An entry returned by find_entry() can become indirect before the caller
 * uses it. Resolve each atomically loaded value, including newly formed chains. */
static zend_always_inline void *zend_accel_hash_entry_data(const zend_accel_hash_entry *entry)
{
	while (1) {
		uintptr_t data = zend_accel_hash_load_data(entry);
		if (!(data & ZEND_ACCEL_HASH_INDIRECT)) {
			return (void *)data;
		}
		entry = zend_accel_hash_indirect_target(data);
	}
}

/* Enumerators need the kind and data from the same snapshot. */
static zend_always_inline void *zend_accel_hash_direct_data(const zend_accel_hash_entry *entry)
{
	uintptr_t data = zend_accel_hash_load_data(entry);
	return (data & ZEND_ACCEL_HASH_INDIRECT) ? NULL : (void *)data;
}

typedef struct _zend_accel_hash {
	/* Bucket heads are untagged entry addresses. */
	uintptr_t             *hash_table;
	zend_accel_hash_entry  *hash_entries;
	uint32_t               num_entries;
	uint32_t               max_num_entries;
	uint32_t               num_direct_entries;
} zend_accel_hash;

void zend_accel_hash_init(zend_accel_hash *accel_hash, uint32_t hash_size);
void zend_accel_hash_clean(zend_accel_hash *accel_hash);

zend_accel_hash_entry* zend_accel_hash_update(
		zend_accel_hash        *accel_hash,
		char                   *key,
		uint32_t               key_length,
		zend_bool               indirect,
		void                   *data);

void* zend_accel_hash_find(
		zend_accel_hash        *accel_hash,
		zend_string            *key);

zend_accel_hash_entry* zend_accel_hash_find_entry(
		zend_accel_hash        *accel_hash,
		zend_string            *key);

void* zend_accel_hash_str_find(
		zend_accel_hash        *accel_hash,
		char                   *key,
		uint32_t               key_length);

zend_accel_hash_entry* zend_accel_hash_str_find_entry(
		zend_accel_hash        *accel_hash,
		char                   *key,
		uint32_t               key_length);

static inline zend_bool zend_accel_hash_is_full(zend_accel_hash *accel_hash)
{
	if (accel_hash->num_entries == accel_hash->max_num_entries) {
		return 1;
	} else {
		return 0;
	}
}

#endif /* ZEND_ACCELERATOR_HASH_H */
