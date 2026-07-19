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
#include <sys/reent.h>

extern "C" void vglSwapBuffers(int has_commondialog);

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

extern "C" void vita_log_write(const char *msg) {
	SceUID fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
	if (fd >= 0) {
		sceIoWrite(fd, msg, sceClibStrnlen(msg, 1024));
		sceIoSyncByFd(fd, 0);
		sceIoClose(fd);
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

static void ensure_mspace(void) {
	if (g_heapBlockId >= 0) return;
	static const size_t heap_sizes[] = {
		256 * 1024 * 1024, 192 * 1024 * 1024, 128 * 1024 * 1024,
		96 * 1024 * 1024, 64 * 1024 * 1024, 32 * 1024 * 1024,
		16 * 1024 * 1024, 8 * 1024 * 1024, 4 * 1024 * 1024, 1 * 1024 * 1024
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
			return;
		}
		sceKernelFreeMemBlock(block);
	}
	{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: ALL ATTEMPTS FAILED\n"); sceClibPrintf("%s", buf); vita_log_write(buf); }
}

// Override vitasdk_get_tls_data to avoid CP15 read (returns NULL on have_libc=0).
// SceLibc module_start=0x0 prevents TLS setup, so CP15 c13 = 0.
// Returning a valid buffer pointer prevents SceLibc internal TLS dereference crashes.
static char g_vita_tls_buffer[1024] __attribute__((aligned(8)));

extern "C" void *vitasdk_get_tls_data(void) {
	return g_vita_tls_buffer;
}

// Override __getreent to return a separate static buffer (NOT g_vita_tls_buffer).
// __getreent returns struct _reent (~120+ bytes) whose fields overlap with the
// pthread TLS linked list head at g_vita_tls_buffer[0..3]. If they share the same
// buffer, _impure_ptr->errno (offset 0) corrupts the TLS list head pointer.
// Use a dedicated reent buffer to prevent this collision.
static char g_vita_reent_buffer[1024] __attribute__((aligned(8)));

extern "C" struct _reent *__getreent(void) {
	return (struct _reent *)g_vita_reent_buffer;
}

__attribute__((constructor(101))) static void _alloc_engine_heap(void) {
	ensure_mspace();
	sceClibPrintf("[VITA] mspace heap: base=%p mspace=%p size=%uMB\n",
		g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20));
	sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
	sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
}

// ========== Standard C allocation — route through mspace ==========

extern "C" void *user_malloc(size_t n) {
	if (!g_mspace) ensure_mspace();
	return g_mspace ? mspace_malloc(g_mspace, n) : nullptr;
}

extern "C" void user_free(void *p) {
	if (!p || !g_mspace) return;
	mspace_free(g_mspace, p);
}

extern "C" void *user_realloc(void *p, size_t n) {
	if (!g_mspace) ensure_mspace();
	return g_mspace ? mspace_realloc(g_mspace, p, n) : nullptr;
}

extern "C" void *user_calloc(size_t nmemb, size_t size) {
	if (!g_mspace) ensure_mspace();
	return g_mspace ? mspace_calloc(g_mspace, nmemb, size) : nullptr;
}

extern "C" void *user_memalign(size_t alignment, size_t size) {
	if (!g_mspace) ensure_mspace();
	return g_mspace ? mspace_memalign(g_mspace, alignment, size) : nullptr;
}

extern "C" size_t user_malloc_usable_size(void *p) {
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

// ========== Module loader ==========
__attribute__((constructor(1000))) static void _vita_load_modules(void) {
	extern unsigned char __bss_start;
	extern unsigned char _end;
	sceClibPrintf("[VITA] __bss_start=%p _end=%p bss_size=%d\n",
		&__bss_start, &_end, (int)((uintptr_t)&_end - (uintptr_t)&__bss_start));
	sceClibPrintf("[VITA] mspace heap: base=%p mspace=%p size=%uMB\n",
		g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20));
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

// ========== SDL GL wrappers ==========
extern "C" int __wrap_SDL_GL_MakeCurrent(void *window, void *ctx) {
	(void)window; (void)ctx;
	return 0;
}

extern "C" void *__wrap_SDL_GL_CreateContext(void *window) {
	(void)window;
	static int dummy_ctx = 0;
	return (void*)&dummy_ctx;
}

extern "C" void __wrap_SDL_GL_DeleteContext(void *context) {
	(void)context;
}

extern "C" int __wrap_SDL_GL_SetAttribute(int attr, int value) {
	(void)attr; (void)value;
	return 0;
}

extern "C" int __wrap_SDL_GL_GetAttribute(int attr, int *value) {
	(void)attr;
	if (value) *value = 0;
	return 0;
}

extern "C" void __wrap_SDL_GL_SwapWindow(void *window) {
	(void)window;
	vglSwapBuffers(0);
}

extern "C" int __wrap_SDL_GL_SetSwapInterval(int interval) {
	(void)interval;
	return 0;
}

extern "C" int __wrap_SDL_GL_GetSwapInterval(void) {
	return 0;
}
