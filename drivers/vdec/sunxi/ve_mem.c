/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <zephyr/cache.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/sys_heap.h>
#include <zephyr/sys/util.h>

#include "ve_log.h"
#include "ve_mem.h"

VE_LOG_DECLARE();

#ifdef CONFIG_VDEC_SUNXI_DEDICATED_POOL
static struct sys_heap ve_heap;
static K_MUTEX_DEFINE(ve_heap_lock);
static bool ve_heap_ready;

void ve_mem_init(void)
{
	size_t bytes = (size_t)CONFIG_VDEC_SUNXI_MAX_MEMORY_KB * 1024U;
	void *base = aligned_alloc(CONFIG_VDEC_SUNXI_MEM_ALIGN, bytes);

	if (base != NULL) {
		sys_heap_init(&ve_heap, base, bytes);
		ve_heap_ready = true;
		LOG_INF("dedicated VE pool: %zu KiB at %p", bytes / 1024U, base);
	} else {
		LOG_ERR("cannot reserve %zu KiB dedicated VE pool", bytes / 1024U);
	}
}
#else
void ve_mem_init(void)
{
}
#endif

void *ve_mem_alloc(size_t size)
{
	size_t alloc_size = ROUND_UP(size, CONFIG_DCACHE_LINE_SIZE);
	void *mem;

#ifdef CONFIG_VDEC_SUNXI_DEDICATED_POOL
	if (ve_heap_ready) {
		k_mutex_lock(&ve_heap_lock, K_FOREVER);
		mem = sys_heap_aligned_alloc(&ve_heap, CONFIG_VDEC_SUNXI_MEM_ALIGN, alloc_size);
		k_mutex_unlock(&ve_heap_lock);
	} else {
		mem = aligned_alloc(CONFIG_VDEC_SUNXI_MEM_ALIGN, alloc_size);
	}
#else
	mem = aligned_alloc(CONFIG_VDEC_SUNXI_MEM_ALIGN, alloc_size);
#endif

	if (mem == NULL) {
		LOG_ERR("out of memory for %zu bytes", size);
	}
	if (IS_ENABLED(CONFIG_VDEC_SUNXI_MEM_TRACE)) {
		static size_t total;

		total += size;
		printk("ALLOC %zu -> %p (total %zu)\n", size, mem, total);
	}

	return mem;
}

void ve_mem_free(void *mem)
{
	if (IS_ENABLED(CONFIG_VDEC_SUNXI_MEM_TRACE)) {
		printk("FREE %p\n", mem);
	}
#ifdef CONFIG_VDEC_SUNXI_DEDICATED_POOL
	if (ve_heap_ready) {
		if (mem != NULL) {
			k_mutex_lock(&ve_heap_lock, K_FOREVER);
			sys_heap_free(&ve_heap, mem);
			k_mutex_unlock(&ve_heap_lock);
		}
		return;
	}
#endif
	free(mem);
}

void ve_mem_flush(const void *mem, size_t size)
{
	uintptr_t start = ROUND_DOWN((uintptr_t)mem, CONFIG_DCACHE_LINE_SIZE);
	uintptr_t end = ROUND_UP((uintptr_t)mem + size, CONFIG_DCACHE_LINE_SIZE);

	sys_cache_data_flush_and_invd_range((void *)start, end - start);
}
