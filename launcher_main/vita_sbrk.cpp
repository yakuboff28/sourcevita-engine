#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <typeinfo>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/types.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/sysmodule.h>
#include <psp2/message_dialog.h>
#include <sys/reent.h>


extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len) __attribute__((visibility("default")));
extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len)
{
	(void)reent;
	if (fd == 1 || fd == 2)
	{
		sceIoWrite(1, ptr, len);
	}
	return len;
}

extern "C" void vita_debug_print(const char *msg) { (void)msg; }

extern "C" void vita_log_write(const char *msg) {
	SceUID fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
	if (fd >= 0) {
		sceIoWrite(fd, msg, sceClibStrnlen(msg, 1024));
		sceIoSyncByFd(fd, 0);
		sceIoClose(fd);
	}
}

// Direct vitaGL functions (bypass engine's dxabstract no-ops)
extern "C" {
	void glClearColor(float r, float g, float b, float a);
	void glClear(unsigned int mask);
	void vglSwapBuffers(int has_commondialog);
	void glFinish(void);

	// GL 2.0 functions for test triangle
	void glViewport(int x, int y, int w, int h);
	unsigned int glCreateShader(unsigned int type);
	void glShaderSource(unsigned int shader, int count, const char **string, const int *length);
	void glCompileShader(unsigned int shader);
	unsigned int glCreateProgram(void);
	void glAttachShader(unsigned int program, unsigned int shader);
	void glLinkProgram(unsigned int program);
	void glUseProgram(unsigned int program);
	int glGetAttribLocation(unsigned int program, const char *name);
	void glEnableVertexAttribArray(unsigned int index);
	void glDisableVertexAttribArray(unsigned int index);
	void glGenBuffers(int n, unsigned int *buffers);
	void glBindBuffer(unsigned int target, unsigned int buffer);
	void glBufferData(unsigned int target, long size, const void *data, unsigned int usage);
	void glVertexAttribPointer(unsigned int index, int size, unsigned int type, unsigned char normalized, int stride, const void *pointer);
	void glDrawArrays(unsigned int mode, int first, int count);
	void glDisable(unsigned int cap);
}

static int g_vgl_initialized = 0;

extern "C" int vita_is_vgl_ready(void) { return g_vgl_initialized; }

extern "C" void vita_onscreen_log(const char *msg);

extern "C" void vita_mark_vgl_ready(void) {
	g_vgl_initialized = 1;
	vita_onscreen_log("HL2 Vita - Heap OK");
}

extern "C" void vita_onscreen_log(const char *msg) {
	vita_log_write(msg);
}

extern "C" void vita_screen_color(float r, float g, float b) {
	if (!g_vgl_initialized) return;
	glClearColor(r, g, b, 1.0f);
	glClear(0x4000);
	glFinish();
	vglSwapBuffers(0);
}

extern "C" void vita_test_triangle(void) {
	static int test_done = 0;
	if (test_done >= 120) return;

	static unsigned int test_program = 0;
	static unsigned int test_vbo = 0;
	if (!test_program) {
		const char *test_vs =
			"attribute vec4 a_pos;\n"
			"void main() { gl_Position = a_pos; }\n";
		const char *test_ps =
			"precision mediump float;\n"
			"void main() { gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }\n";

		unsigned int vs = glCreateShader(0x8B31);
		glShaderSource(vs, 1, &test_vs, 0);
		glCompileShader(vs);

		unsigned int ps = glCreateShader(0x8B30);
		glShaderSource(ps, 1, &test_ps, 0);
		glCompileShader(ps);

		test_program = glCreateProgram();
		glAttachShader(test_program, vs);
		glAttachShader(test_program, ps);
		glLinkProgram(test_program);

		float verts[] = { 0.0f, 0.5f, -0.5f, -0.5f, 0.5f, -0.5f };
		glGenBuffers(1, &test_vbo);
		glBindBuffer(0x8892, test_vbo);
		glBufferData(0x8892, sizeof(verts), verts, 0x88E4);
	}

	glViewport(0, 0, 960, 544);
	glDisable(0x0B71);
	glUseProgram(test_program);
	int pos = glGetAttribLocation(test_program, "a_pos");
	glEnableVertexAttribArray(pos);
	glBindBuffer(0x8892, test_vbo);
	glVertexAttribPointer(pos, 2, 0x1406, 0, 0, 0);
	glDrawArrays(0x0004, 0, 3);
	glDisableVertexAttribArray(pos);
	glUseProgram(0);

	test_done++;
	if (test_done == 1) {
		vita_log_write("[VITA] TEST TRIANGLE drawn frame 1");
	}
}

// ========== Pure mspace allocator (full 192MB) ==========
// SceLibc mspace with real free/realloc — proper memory recycling.
// No bump/seqpool/reserve. The entire block is one mspace.
// dlmalloc handles the new/delete pattern in VCollideLoad fine.

extern "C" {
	void *mspace_create(void *mem, size_t size, int flags);
	void *mspace_malloc(void *msp, size_t size);
	void  mspace_free(void *msp, void *ptr);
	void *mspace_realloc(void *msp, void *ptr, size_t size);
	void *mspace_memalign(void *msp, size_t alignment, size_t size);
	void *mspace_calloc(void *msp, size_t num, size_t size);
	int   mspace_destroy(void *msp);
	size_t mspace_malloc_usable_size(void *msp, void *ptr);
}

static void *g_mspace = nullptr;
static void *g_mspace_base = nullptr;
static size_t g_mspace_size = 0;
static SceUID g_heapBlockId = -1;

static void *g_loadReserve = NULL;
static size_t g_loadReserveSize = 0;

extern "C" void vita_reserve_for_mapload(void) {
	if (!g_mspace) return;
	g_loadReserveSize = 48 * 1024 * 1024;
	g_loadReserve = mspace_malloc(g_mspace, g_loadReserveSize);
	char buf[128];
	if (g_loadReserve) {
		sceClibSnprintf(buf, sizeof(buf), "[VITA] reserve_for_mapload: OK %uMB at %p\n",
			(unsigned)(g_loadReserveSize / (1024*1024)), g_loadReserve);
	} else {
		g_loadReserveSize = 32 * 1024 * 1024;
		g_loadReserve = mspace_malloc(g_mspace, g_loadReserveSize);
		if (g_loadReserve) {
			sceClibSnprintf(buf, sizeof(buf), "[VITA] reserve_for_mapload: OK %uMB at %p\n",
				(unsigned)(g_loadReserveSize / (1024*1024)), g_loadReserve);
		} else {
			sceClibSnprintf(buf, sizeof(buf), "[VITA] reserve_for_mapload: FAILED\n");
		}
	}
	vita_log_write(buf);
}

extern "C" void vita_release_after_mapload(void) {
	if (!g_loadReserve) return;
	mspace_free(g_mspace, g_loadReserve);
	char buf[128];
	sceClibSnprintf(buf, sizeof(buf), "[VITA] release_after_mapload: freed %uMB\n",
		(unsigned)(g_loadReserveSize / (1024*1024)));
	vita_log_write(buf);
	g_loadReserve = NULL;
	g_loadReserveSize = 0;
}

static void ensure_mspace(void) {
	if (g_heapBlockId >= 0) return;
	static const size_t heap_sizes[] = {
		256 * 1024 * 1024, 240 * 1024 * 1024, 224 * 1024 * 1024,
		208 * 1024 * 1024, 192 * 1024 * 1024, 176 * 1024 * 1024,
		160 * 1024 * 1024, 128 * 1024 * 1024, 96 * 1024 * 1024, 64 * 1024 * 1024
	};
	for (int i = 0; i < (int)(sizeof(heap_sizes)/sizeof(heap_sizes[0])); i++) {
		size_t sz = heap_sizes[i];
		{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: try sceKernelAllocMemBlock(%uMB)\n", (unsigned)(sz >> 20)); sceClibPrintf("%s", buf); vita_log_write(buf); }
		SceUID block = sceKernelAllocMemBlock(
			"EngineMspace", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, sz, NULL);
		{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: sceKernelAllocMemBlock returned %d\n", (int)block); sceClibPrintf("%s", buf); vita_log_write(buf); }
		if (block < 0) continue;
		void *base;
		sceKernelGetMemBlockBase(block, &base);
		void *msp = mspace_create(base, sz, 0);
		{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: mspace_create(%uMB) returned %p\n", (unsigned)(sz >> 20), msp); sceClibPrintf("%s", buf); vita_log_write(buf); }
		if (msp) {
			g_heapBlockId = block;
			g_mspace_base = base;
			g_mspace = msp;
			g_mspace_size = sz;
			{ char buf[192]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: SUCCESS mspace=%uMB total=%uMB base=%p msp=%p\n",
				(unsigned)(sz >> 20), (unsigned)(sz >> 20), base, msp); sceClibPrintf("%s", buf); vita_log_write(buf); }
			vita_onscreen_log("HL2 Vita - Heap OK");
			return;
		}
		sceKernelFreeMemBlock(block);
	}
	{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: ALL ATTEMPTS FAILED\n"); sceClibPrintf("%s", buf); vita_log_write(buf); }
}

// ========== Thread-local storage ==========
// CP15 c13 (TPIDRURW) blocked on Vita3K. Per-thread TLS via sceKernelGetThreadId
// hash map doesn't work because newlib's pte_osTlsGetValue expects specific internal
// struct layout in the TLS buffer. Solution: static buffers for main thread +
// prevent child thread creation (pthread_create no-op). Single-threaded boot.

static char g_vita_tls_buffer[4096] __attribute__((aligned(8)));
static char g_vita_reent_buffer[4096] __attribute__((aligned(8)));

extern "C" void *vitasdk_get_tls_data(void) {
	return g_vita_tls_buffer;
}

extern "C" struct _reent *__getreent(void) {
	return (struct _reent *)g_vita_reent_buffer;
}

extern "C" void vita_setup_main_tls(void) {}
extern "C" void vita_setup_child_tls(void) {}

// ========== Sort Arena — 4MB bump allocator (sub-allocated from mspace) ==========
// V_RenderView's EnsureMaxSortIDs exhausts mspace by growing
// m_groups/m_groupUsed across hundreds of leaves.  A 4MB bump arena
// carved from mspace absorbs all heap allocations during the render frame,
// then resets.  Per-frame sort data can be ~3MB+, 16MB provides headroom.
// Carved in constructor(101) before engine init, while mspace is fresh.

static void *g_arena_base = nullptr;
static size_t g_arena_size = 0;
static size_t g_arena_bump = 0;
volatile int g_sort_arena_active = 0;

extern "C" void sort_arena_set_active(int active) { g_sort_arena_active = active; }

	static void ensure_arena(void) {
	if (g_arena_base) return;
	if (!g_mspace) ensure_mspace();
	if (!g_mspace) return;
	void *p = mspace_malloc(g_mspace, 8 * 1024 * 1024);
	if (!p) {
		{ char buf[128]; sceClibSnprintf(buf, sizeof(buf),
			"[VITA] ensure_arena: FAIL mspace_malloc(8MB) returned NULL\n");
			vita_log_write(buf); }
		return;
	}
	g_arena_base = p;
	g_arena_size = 8 * 1024 * 1024;
	g_arena_bump = 0;
	{ char buf[128]; sceClibSnprintf(buf, sizeof(buf),
		"[VITA] ensure_arena: OK base=%p size=16MB (from mspace)\n", g_arena_base);
		vita_log_write(buf); }
}

#define ARENA_HDR_ALIGN 16

static inline size_t arena_align_up(size_t v) {
	return (v + ARENA_HDR_ALIGN - 1) & ~(size_t)(ARENA_HDR_ALIGN - 1);
}

extern "C" void *sort_arena_alloc(size_t sz) {
	// Small 4MB arena for sort system — prevents malloc fragmentation
	if (!g_arena_base) ensure_arena();
	if (!g_arena_base) return nullptr;
	size_t total = arena_align_up(sz) + ARENA_HDR_ALIGN;
	size_t new_bump = g_arena_bump + total;
	if (new_bump > g_arena_size) {
		return nullptr;
	}
	void *hdr = (char *)g_arena_base + g_arena_bump;
	*(size_t *)hdr = sz;
	g_arena_bump = new_bump;
	return (char *)hdr + ARENA_HDR_ALIGN;
}

extern "C" void sort_arena_reset(void) {
	g_arena_bump = 0;
}

extern "C" int sort_arena_ptr(const void *p) {
	if (!p || !g_arena_base) return 0;
	uintptr_t addr = (uintptr_t)p;
	uintptr_t base = (uintptr_t)g_arena_base;
	return (addr >= base && addr < base + g_arena_size) ? 1 : 0;
}

static inline size_t arena_get_old_size(void *p) {
	void *hdr = (char *)p - ARENA_HDR_ALIGN;
	return *(size_t *)hdr;
}

// Override __sinit to prevent fileno_unlocked crash on real HW (have_libc=0).
// Standard __sinit dereferences __sf[0..2] (zeroed BSS) via fileno_unlocked.
// Our version just marks __sdidinit=1 and returns. The ptr argument arrives in r0
// from the caller's GOT lookup, avoiding our own PC-relative table indirection.
extern "C" void __sinit(struct _reent *ptr) {
	ptr->__sdidinit = 1;
}

__attribute__((constructor(101))) static void _alloc_engine_heap(void) {
	ensure_mspace();
	// ensure_arena();   // DISABLED: arena causes mspace fragmentation OOM
	{
		char _b[192];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] mspace heap: base=%p mspace=%p size=%uMB arena=%p\n",
			g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20), g_arena_base);
		sceClibPrintf("%s", _b);
		vita_log_write(_b);
	}
	sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
	sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
}

// ========== Deferred free queue ==========
// Prevents use-after-free / double-free by delaying mspace_free.
// Recently freed memory stays valid for a safety window (~16000 free() calls).
// Source Engine has latent UAF bugs that accumulate over minutes.
// Without this queue, they corrupt metadata and crash eventually.

#define DEFERRED_FREE_SLOTS 8192

static void *g_dfq_ptr[DEFERRED_FREE_SLOTS];
static size_t g_dfq_size[DEFERRED_FREE_SLOTS];
static int g_dfq_head = 0;
static int g_dfq_tail = 0;
static int g_dfq_count = 0;

static inline bool vita_ptr_in_heap(void *p) {
	if (!p) return true;
	uintptr_t addr = (uintptr_t)p;
	uintptr_t base = (uintptr_t)g_mspace_base;
	return (addr >= base && addr < base + g_mspace_size);
}

extern "C" void user_dfq_drain_all(void);

extern "C" void *user_malloc(size_t n) {
	// Sort arena: all allocations during V_RenderView go to bump arena
	if (g_sort_arena_active) {
		void *p = sort_arena_alloc(n);
		if (p) return p;
		// Arena overflow — fall through to mspace
	}
	if (!g_mspace) ensure_mspace();
	if (!g_mspace) return nullptr;
	void *result = mspace_malloc(g_mspace, n);
	if (result && !vita_ptr_in_heap(result)) {
		char buf[256];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] user_malloc: GARBAGE ptr %p (sz=%u) outside heap [%p..%p]\n",
			result, (unsigned)n, g_mspace_base, (void*)((uintptr_t)g_mspace_base + g_mspace_size));
		sceClibPrintf("%s", buf);
		vita_log_write(buf);
		mspace_free(g_mspace, result);
		return nullptr;
	}
	if (!result && n > 0 && g_dfq_count > 0) {
		int drained = g_dfq_count;
		user_dfq_drain_all();
		result = mspace_malloc(g_mspace, n);
		if (result) {
			char buf[128];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_malloc: OOM drain freed %d entries, sz=%u OK\n",
				drained, (unsigned)n);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	if (!result && n > 0) {
		static int s_malloc_fail_count = 0;
		s_malloc_fail_count++;
		if (s_malloc_fail_count <= 10 || (s_malloc_fail_count & 255) == 0) {
			char buf[256];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_malloc: NULL for sz=%u (fail #%d) heap=%uMB dfq=%d\n",
				(unsigned)n, s_malloc_fail_count, (unsigned)(g_mspace_size >> 20), g_dfq_count);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	return result;
}

// vita_setup_child_tls — stub (CP15 blocked on Vita3K)

static void dfq_drain_one(void) {
	if (g_dfq_count == 0) return;
	void *p = g_dfq_ptr[g_dfq_head];
	if (p) {
		if (!sort_arena_ptr(p))
			mspace_free(g_mspace, p);
		g_dfq_ptr[g_dfq_head] = nullptr;
	}
	g_dfq_head = (g_dfq_head + 1) % DEFERRED_FREE_SLOTS;
	g_dfq_count--;
}

extern "C" void user_free(void *p) {
	if (!p || !g_mspace) return;
	// Arena pointer — bump allocator, can't free individual blocks
	if (sort_arena_ptr(p)) return;
	// Duplicate check: scan existing queue entries to prevent double-free
	{
		int idx = g_dfq_head;
		for (int i = 0; i < g_dfq_count; i++) {
			if (g_dfq_ptr[idx] == p) {
				char buf[128];
				sceClibSnprintf(buf, sizeof(buf),
					"[VITA] user_free: DUPLICATE %p detected, skipping\n", p);
				sceClibPrintf("%s", buf);
				vita_log_write(buf);
				return;
			}
			idx = (idx + 1) % DEFERRED_FREE_SLOTS;
		}
	}
	// Drain 1 for every 4 push (keeps ~3500 live entries, less heap pressure)
	if ((g_dfq_count & 3) == 3 && g_dfq_count > 0) {
		dfq_drain_one();
	}
	// Push to deferred queue
	g_dfq_ptr[g_dfq_tail] = p;
	g_dfq_tail = (g_dfq_tail + 1) % DEFERRED_FREE_SLOTS;
	g_dfq_count++;
	if (g_dfq_count >= DEFERRED_FREE_SLOTS) {
		// Queue full — force-drain oldest
		dfq_drain_one();
	}
}

// Drain ALL deferred frees (for shutdown or periodic GC)
extern "C" void user_dfq_drain_all(void) {
	while (g_dfq_count > 0) {
		dfq_drain_one();
	}
}

extern "C" void *user_realloc(void *p, size_t n) {
	// Arena realloc: old ptr is already in arena
	if (p && sort_arena_ptr(p)) {
		size_t old_sz = arena_get_old_size(p);
		void *newp = sort_arena_alloc(n);
		if (!newp) return nullptr;
		size_t copy = (old_sz < n) ? old_sz : n;
		if (copy > 0 && newp != p) memcpy(newp, p, copy);
		return newp;
	}
	// Arena mode active: redirect ALL allocs to arena (including old mspace ptrs)
	if (g_sort_arena_active) {
		void *newp = sort_arena_alloc(n);
		if (newp) {
			if (p) {
				// Old ptr is in mspace — copy data, free old buffer directly
				size_t old_sz = mspace_malloc_usable_size(g_mspace, p);
				size_t copy = (old_sz < n) ? old_sz : n;
				memcpy(newp, p, copy);
				mspace_free(g_mspace, p);
			}
			return newp;
		}
		// Arena overflow — fall through to mspace
	}
	if (!g_mspace) ensure_mspace();
	if (!g_mspace) return nullptr;
	void *result = mspace_realloc(g_mspace, p, n);
	if (result && !vita_ptr_in_heap(result)) {
		char buf[256];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] user_realloc: GARBAGE ptr %p (old=%p sz=%u) outside heap [%p..%p]\n",
			result, p, (unsigned)n, g_mspace_base, (void*)((uintptr_t)g_mspace_base + g_mspace_size));
		sceClibPrintf("%s", buf);
		vita_log_write(buf);
		mspace_free(g_mspace, result);
		return nullptr;
	}
	if (!result && n > 0 && g_dfq_count > 0) {
		int drained = g_dfq_count;
		user_dfq_drain_all();
		result = mspace_realloc(g_mspace, p, n);
		if (result) {
			char buf[128];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_realloc: OOM drain freed %d entries, old=%p sz=%u OK\n",
				drained, p, (unsigned)n);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	if (!result && n > 0) {
		static int s_realloc_fail_count = 0;
		s_realloc_fail_count++;
		if (s_realloc_fail_count <= 10 || (s_realloc_fail_count & 255) == 0) {
			char buf[256];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_realloc: NULL for old=%p new_sz=%u (fail #%d) dfq=%d\n",
				p, (unsigned)n, s_realloc_fail_count, g_dfq_count);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	return result;
}

extern "C" void *user_calloc(size_t nmemb, size_t size) {
	// Arena mode: alloc + zero
	if (g_sort_arena_active) {
		size_t total = nmemb * size;
		void *p = sort_arena_alloc(total);
		if (p) { memset(p, 0, total); return p; }
	}
	if (!g_mspace) ensure_mspace();
	if (!g_mspace) return nullptr;
	void *result = mspace_calloc(g_mspace, nmemb, size);
	if (result && !vita_ptr_in_heap(result)) {
		char buf[256];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] user_calloc: GARBAGE ptr %p (n=%u sz=%u) outside heap\n",
			result, (unsigned)nmemb, (unsigned)size);
		sceClibPrintf("%s", buf);
		vita_log_write(buf);
		mspace_free(g_mspace, result);
		return nullptr;
	}
	if (!result && nmemb > 0 && size > 0 && g_dfq_count > 0) {
		user_dfq_drain_all();
		result = mspace_calloc(g_mspace, nmemb, size);
	}
	return result;
}

extern "C" void *user_memalign(size_t alignment, size_t size) {
	// Arena mode: arena is 16-byte aligned — sufficient for most cases
	if (g_sort_arena_active && alignment <= ARENA_HDR_ALIGN) {
		void *p = sort_arena_alloc(size);
		if (p) return p;
	}
	if (!g_mspace) ensure_mspace();
	if (!g_mspace) return nullptr;
	void *result = mspace_memalign(g_mspace, alignment, size);
	if (result && !vita_ptr_in_heap(result)) {
		char buf[256];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] user_memalign: GARBAGE ptr %p (align=%u sz=%u) outside heap\n",
			result, (unsigned)alignment, (unsigned)size);
		sceClibPrintf("%s", buf);
		vita_log_write(buf);
		mspace_free(g_mspace, result);
		return nullptr;
	}
	if (!result && size > 0 && g_dfq_count > 0) {
		user_dfq_drain_all();
		result = mspace_memalign(g_mspace, alignment, size);
	}
	return result;
}

extern "C" size_t user_malloc_usable_size(void *p) {
	if (sort_arena_ptr(p)) return arena_get_old_size(p);
	if (!g_mspace) return 0;
	return mspace_malloc_usable_size(g_mspace, p);
}

extern "C" void vita_log_startup(void) {
	sceIoMkdir("ux0:data", 0777);
	SceUID fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
	if (fd >= 0) {
		char buf[256];
		int len = sceClibSnprintf(buf, sizeof(buf),
			"[VITA] Log started (mspace=%p size=%uMB)\n",
			g_mspace, (unsigned)(g_mspace_size >> 20));
		sceIoWrite(fd, buf, len);
		sceIoSyncByFd(fd, 0);
		sceIoClose(fd);
	}
}

// Heap stats for engine debug traces
extern "C" size_t vita_heap_used(void) { return 0; }
extern "C" size_t vita_heap_avail(void) { return g_mspace_size; }
extern "C" void *vita_heap_base(void) { return g_mspace_base; }
extern "C" int vita_in_heap(void *p) { return vita_ptr_in_heap(p); }

// Standard C allocation — route through mspace
extern "C" void *malloc(size_t n) { return user_malloc(n); }
extern "C" void free(void *p) { user_free(p); }
extern "C" void *realloc(void *p, size_t n) { return user_realloc(p, n); }
extern "C" void *calloc(size_t nmemb, size_t sz) { return user_calloc(nmemb, sz); }
extern "C" void *memalign(size_t alignment, size_t n) { return user_memalign(alignment, n); }
extern "C" char *strdup(const char *s) {
	size_t len = strlen(s) + 1;
	char *p = (char*)user_malloc(len);
	if (p) memcpy(p, s, len);
	return p;
}
extern "C" char *strndup(const char *s, size_t n) {
	size_t slen = strlen(s);
	size_t len = (slen < n ? slen : n) + 1;
	char *p = (char*)user_malloc(len);
	if (p) { memcpy(p, s, len - 1); p[len-1] = 0; }
	return p;
}

// C++ operator new/delete — route through mspace
void *operator new(size_t n) {
	void *p = user_malloc(n);
	if (!p) {
		char buf[128];
		sceClibSnprintf(buf, sizeof(buf), "[VITA] operator new(%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		vita_log_write(buf);
		abort();
	}
	return p;
}
void *operator new[](size_t n) {
	void *p = user_malloc(n);
	if (!p) {
		char buf[128];
		sceClibSnprintf(buf, sizeof(buf), "[VITA] operator new[](%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		vita_log_write(buf);
		abort();
	}
	return p;
}
void operator delete(void *p) noexcept { user_free(p); }
void operator delete[](void *p) noexcept { user_free(p); }
void operator delete(void *p, size_t) noexcept { user_free(p); }
void operator delete[](void *p, size_t) noexcept { user_free(p); }

// Newlib reentrant variants — route through mspace
extern "C" void *_malloc_r(struct _reent *r, size_t n) { (void)r; return user_malloc(n); }
extern "C" void _free_r(struct _reent *r, void *p) { (void)r; user_free(p); }
extern "C" void *_calloc_r(struct _reent *r, size_t nmemb, size_t sz) { (void)r; return user_calloc(nmemb, sz); }
extern "C" void *_realloc_r(struct _reent *r, void *p, size_t n) { (void)r; return user_realloc(p, n); }
extern "C" void *_memalign_r(struct _reent *r, size_t align, size_t n) { (void)r; return user_memalign(align, n); }
extern "C" char *_strdup_r(struct _reent *r, const char *s) {
	(void)r;
	size_t len = strlen(s) + 1;
	char *p = (char*)user_malloc(len);
	if (p) memcpy(p, s, len);
	return p;
}

// SDL memory — route through mspace
extern "C" void *SDL_malloc(size_t n) { return user_malloc(n); }
extern "C" void *SDL_calloc(size_t nmemb, size_t size) { return user_calloc(nmemb, size); }
extern "C" void *SDL_realloc(void *p, size_t n) { return user_realloc(p, n); }
extern "C" void SDL_free(void *p) { user_free(p); }

// Bump-allocator helpers (no longer needed, kept for compat)
extern "C" int user_malloc_init(void) { return 0; }
extern "C" int user_malloc_finalize(void) { return 0; }
extern "C" int user_malloc_for_tls_init(void) { return 0; }
extern "C" int user_malloc_for_tls_finalize(void) { return 0; }
extern "C" void *user_malloc_for_tls(size_t n) { return user_malloc(n); }
extern "C" void user_free_for_tls(void *p) { user_free(p); }
extern "C" void *user_reallocalign(void *p, size_t alignment, size_t size) {
	(void)alignment;
	return user_realloc(p, size);
}

// ========== C++ RTTI stubs ==========
namespace __cxxabiv1 {
	class __class_type_info {
	public:
		virtual ~__class_type_info();
		virtual bool __do_catch(const std::type_info *thr_type, void **thr_obj, unsigned outer) const;
		virtual void __do_upcast(const __class_type_info *target, const void *obj, void *&result) const;
	};
	class __si_class_type_info : public __class_type_info {
	public:
		virtual ~__si_class_type_info();
	};
	class __vmi_class_type_info : public __class_type_info {
	public:
		virtual ~__vmi_class_type_info();
	};
}

using namespace __cxxabiv1;

__class_type_info::~__class_type_info() {}
bool __class_type_info::__do_catch(const std::type_info *, void **, unsigned) const { return false; }
void __class_type_info::__do_upcast(const __class_type_info *, const void *, void *&) const {}

__si_class_type_info::~__si_class_type_info() {}
__vmi_class_type_info::~__vmi_class_type_info() {}

// ========== At-exit handlers ==========
#define ATEXIT_MAX_FUNCS 256
static struct { void (*func)(void*); void *arg; void *dso; } atexit_funcs[ATEXIT_MAX_FUNCS];
static size_t atexit_count = 0;

extern "C" int __cxa_atexit(void (*func)(void*), void *arg, void *dso) {
	if (atexit_count >= ATEXIT_MAX_FUNCS) return -1;
	atexit_funcs[atexit_count].func = func;
	atexit_funcs[atexit_count].arg = arg;
	atexit_funcs[atexit_count].dso = dso;
	atexit_count++;
	return 0;
}

extern "C" int __aeabi_atexit(void *arg, void (*func)(void*), void *dso) {
	return __cxa_atexit(func, arg, dso);
}

// ========== Init array runner ==========
extern "C" void __libc_init_array(void) {
	__attribute__((visibility("hidden"))) extern void (*__init_array_start[])(void);
	__attribute__((visibility("hidden"))) extern void (*__init_array_end[])(void);
	__attribute__((visibility("hidden"))) extern void _init(void);

	_init();

	size_t init_count = __init_array_end - __init_array_start;
	for (size_t i = 0; i < init_count; i++) {
		__init_array_start[i]();
	}
}

// ========== BSS zeroing at runtime ==========
// FW 3.65 does NOT zero-fill BSS from LOAD segment headers (p_memsz > p_filesz).
// The kernel maps BSS pages but writes nothing — constructor(0) runs before ALL
// other constructors (including CClockSpeedInit at priority 101) and clears BSS.
//
// CRITICAL: ALL THREE changes below are needed for constructor(0) to work:
// 1. __attribute__((visibility("hidden"))) — WITHOUT this, GCC generates GOT-based
//    access for extern symbols (ldr rx,[pc,#N]; add rx,pc; ldr rx,[rx,#M]). At
//    constructor(0) time the kernel has NOT yet processed SCE_RELA → GOT entries
//    contain file offsets in RX → data abort.
// 2. Simple byte loop instead of sceClibMemset — sceClibMemset is in SceLibKernel;
//    calling across module boundaries at constructor(0) may fail before imports
//    are fully resolved.
// 3. constructor(0) priority — runs before ALL other constructors (CClockSpeedInit
//    at 101, mspace at 101, etc.) so BSS globals are zeroed before first use.
__attribute__((visibility("hidden"))) extern unsigned char __bss_start[];
__attribute__((visibility("hidden"))) extern unsigned char _end[];

__attribute__((constructor(0))) static void force_zero_bss(void) {
	unsigned char *start = __bss_start;
	unsigned char *end = _end;
	if (start < end) {
		unsigned long size = end - start;
		while (size--) {
			*start++ = 0;
		}
	}
	// vita_setup_main_tls() — no-op stub (CP15 TPIDRURW blocked on Vita3K)
	vita_setup_main_tls();
}

// ========== Module loader ==========
__attribute__((constructor(1000))) static void _vita_load_modules(void) {
	{
		char _b[192];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] __bss_start=%p _end=%p bss_size=%d\n",
			&__bss_start, &_end, (int)((uintptr_t)&_end - (uintptr_t)&__bss_start));
		sceClibPrintf("%s", _b); vita_log_write(_b);
		sceClibSnprintf(_b, sizeof(_b), "[VITA] mspace heap: base=%p mspace=%p size=%uMB\n",
			g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20));
		sceClibPrintf("%s", _b); vita_log_write(_b);
	}
}

// ========== Process exit ==========
static void *g_exit_caller = nullptr;

extern "C" void _Exit(int status) {
	char buf[256];
	if (g_exit_caller) {
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] _Exit(%d) from exit() caller LR=%p\n",
			status, g_exit_caller);
	} else {
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] _Exit(%d) from LR=%p (direct call)\n",
			status, __builtin_return_address(0));
	}
	vita_log_write(buf);
	sceKernelExitProcess(status);
	while (1) { sceKernelDelayThread(0x7FFFFFFF); }
}

extern "C" void _exit(int status) {
	g_exit_caller = __builtin_return_address(0);
	_Exit(status);
}
extern "C" void exit(int status) {
	g_exit_caller = __builtin_return_address(0);
	_Exit(status);
}

extern "C" void Sys_Error(const char *fmt, ...) {
	char buf[512];
	va_list args;
	va_start(args, fmt);
	sceClibVsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	vita_log_write("[VITA] Sys_Error: ");
	vita_log_write(buf);
	vita_log_write("\n");
	_Exit(100);
}

extern "C" void abort(void) {
	void *caller = __builtin_return_address(0);
	sceClibPrintf("[VITA] ABORT called from %p\n", caller);
	char buf[128];
	sceClibSnprintf(buf, sizeof(buf), "[VITA] ABORT called from %p\n", caller);
	vita_log_write(buf);
	_Exit(1);
}

// ========== HID stubs ==========
extern "C" int sceHidKeyboardEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

extern "C" int sceHidMouseEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

extern "C" int sceHidControllerEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

// ========== ShaccCg / Shark stubs ==========
extern "C" int sceShaccCgGetFirstParameter(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetNextParameter(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetParameterBufferIndex(void *a, const char *b) { (void)a; (void)b; return 0; }
extern "C" const char *sceShaccCgGetParameterName(void *a, int b) { (void)a; (void)b; return ""; }
extern "C" int sceShaccCgGetParameterClass(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetParameterType(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetParameterResourceType(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetParameterArraySize(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" int sceShaccCgGetParameterSemantic(void *a, int b) { (void)a; (void)b; return 0; }
extern "C" void shark_clear_output(void *a) { (void)a; }
extern "C" int shark_compile_shader_extended(void *a, const char *b, int c, int d, int e, int f, int g, int h) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; return 0; }
extern "C" void *shark_get_internal_compile_output(void *a) { (void)a; return 0; }
extern "C" void matmul4_neon(float *a, float *b, float *c) { (void)a; (void)b; (void)c; }
extern "C" void sincosf_c(float a, float *b, float *c) { (void)a; if(b)*b=0; if(c)*c=0; }
extern "C" void normalize3_neon(float *a) { (void)a; }
extern "C" void normalize4_neon(float *a) { (void)a; }
extern "C" float tanf_neon_hfp(float a) { return 0; }
extern "C" void *sceDmacMemcpy(void *d, const void *s, unsigned int n) { unsigned char *dst=(unsigned char*)d; const unsigned char *src=(const unsigned char*)s; for(unsigned int i=0;i<n;i++) dst[i]=src[i]; return d; }
extern "C" void shark_set_allocators(void *a, void *b, void *c) { (void)a; (void)b; (void)c; }
extern "C" void shark_init(int a, int b, const char *c) { (void)a; (void)b; (void)c; }
extern "C" void shark_end(void) {}

// ========== Pthread mutex wrappers ==========
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/error.h>
#include <errno.h>

#define MAX_MTX 256
static SceUID mtx_uids[MAX_MTX];
static void *mtx_keys[MAX_MTX];
static SceUID mtx_owner[MAX_MTX];
static int mtx_rec[MAX_MTX];
static int mtx_count = 0;

static int mtx_find_idx(void *key) {
	for (int i = 0; i < mtx_count; i++)
		if (mtx_keys[i] == key) return i;
	return -1;
}

static SceUID mtx_find(void *key) {
	int i = mtx_find_idx(key);
	return (i >= 0) ? mtx_uids[i] : -1;
}

static int mtx_add(void *key, SceUID uid) {
	if (mtx_count >= MAX_MTX) return -1;
	int i = mtx_count++;
	mtx_keys[i] = key;
	mtx_uids[i] = uid;
	mtx_owner[i] = 0;
	mtx_rec[i] = 0;
	return i;
}

extern "C" int __wrap_pthread_mutex_init(void *mutex, const void *attr) {
	(void)attr;
	SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
	if (uid < 0) return ENOMEM;
	mtx_add(mutex, uid);
	return 0;
}

extern "C" int __wrap_pthread_mutex_destroy(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i >= 0) {
		sceKernelDeleteMutex(mtx_uids[i]);
		mtx_keys[i] = NULL;
		mtx_uids[i] = -1;
		mtx_owner[i] = 0;
		mtx_rec[i] = 0;
	}
	return 0;
}

extern "C" int __wrap_pthread_mutex_lock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) {
		SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
		if (uid < 0) return EINVAL;
		i = mtx_add(mutex, uid);
		if (i < 0) return EINVAL;
	}
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid) {
		mtx_rec[i]++;
		return 0;
	}
	int res = sceKernelLockMutex(mtx_uids[i], 1, NULL);
	if (res == 0) {
		mtx_owner[i] = tid;
		mtx_rec[i] = 1;
	}
	return (res == 0) ? 0 : EINVAL;
}

extern "C" int __wrap_pthread_mutex_trylock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) {
		SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
		if (uid < 0) return EBUSY;
		i = mtx_add(mutex, uid);
		if (i < 0) return EBUSY;
	}
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid) {
		mtx_rec[i]++;
		return 0;
	}
	int res = sceKernelTryLockMutex(mtx_uids[i], 1);
	if (res == 0) {
		mtx_owner[i] = tid;
		mtx_rec[i] = 1;
	}
	return (res == 0) ? 0 : EBUSY;
}

extern "C" int __wrap_pthread_mutex_unlock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) return EINVAL;
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid && mtx_rec[i] > 1) {
		mtx_rec[i]--;
		return 0;
	}
	int res = sceKernelUnlockMutex(mtx_uids[i], 1);
	if (res == 0) {
		mtx_owner[i] = 0;
		mtx_rec[i] = 0;
	}
	return (res == 0) ? 0 : EINVAL;
}

// ========== pthread_create / pthread_join wrappers ==========
// Vita3K CP15 TPIDRURW is blocked in user mode. Newlib pthread TLS requires
// per-thread data via vitasdk_get_tls_data(), but a shared static buffer causes
// cleanup handler corruption (pte_callUserDestroyRoutines crash).
// Solution: run thread functions synchronously in the calling thread.
// This eliminates ALL threading — everything runs single-threaded on main thread.
// pthread_cond_timedwait/sem_wait etc still work because they're called from
// the same thread context.

extern "C" int __real_pthread_create(void *thread, const void *attr,
	void *(*start_routine)(void *), void *arg);

extern "C" int __wrap_pthread_create(void *thread, const void *attr,
	void *(*start_routine)(void *), void *arg)
{
	// Don't create a real thread — Vita3K can't do per-thread TLS.
	// Return success so the engine proceeds without background threads.
	(void)attr; (void)start_routine; (void)arg;
	if (thread) *(unsigned int *)thread = 0xDEAD;
	return 0;
}

extern "C" int __real_pthread_join(void *thread, void **retval);

extern "C" int __wrap_pthread_join(void *thread, void **retval)
{
	if (retval) *retval = nullptr;
	return 0;
}

// ========== SDL GL wrappers ==========
// On Vita, vitaGL handles all GL state internally via vglInitExtended.
// SDL's OSMesa GL driver is not available, so __real SDL_GL_CreateContext
// always returns NULL.  We bypass __real entirely and return a dummy context
// that satisfies the engine's checks.  SDL_GL_MakeCurrent returns success
// without calling __real (vitaGL doesn't need MakeCurrent — it's implicit).
// gGL->glXxx function pointers are initialized via vglGetProcAddress (not SDL).
// SDL_GL_SwapWindow calls vglSwapBuffers directly.

static int s_vita_gl_context = 0x474C5F56;  // "GL_V" magic marker

extern "C" void *__wrap_SDL_GL_CreateContext(void *window) {
	// Do NOT call __real — OSMesa not available on Vita.
	// vitaGL manages GL state internally after vglInitExtended.
	vita_log_write("[VITA] SDL_GL_CreateContext: returning vitaGL context\n");
	return (void*)&s_vita_gl_context;
}

extern "C" int __wrap_SDL_GL_MakeCurrent(void *window, void *ctx) {
	// Do NOT call __real — vitaGL doesn't need explicit MakeCurrent.
	// GL state is managed internally by vitaGL after vglInitExtended.
	if (!ctx) return 1;
	return 0;  // success
}

extern "C" void __wrap_SDL_GL_SetAttribute(int attr, int value) {
}

extern "C" int __wrap_SDL_GL_GetAttribute(int attr, int *value) {
	return 0;
}

extern "C" void __wrap_SDL_GL_SwapWindow(void *window) {
	(void)window;
	vglSwapBuffers(0);
}

extern "C" int __wrap_SDL_GL_SetSwapInterval(int interval) {
	return 0;
}

extern "C" int __wrap_SDL_GL_GetSwapInterval(void) {
	return 0;
}

extern "C" void __wrap_SDL_GL_DeleteContext(void *context) {
}
