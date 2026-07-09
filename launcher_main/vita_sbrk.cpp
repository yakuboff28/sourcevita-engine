#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <typeinfo>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/types.h>
#include <psp2/io/fcntl.h>
#include <psp2/sysmodule.h>
#include <sys/reent.h>

extern "C" void vglSwapBuffers(int has_commondialog);

extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len) __attribute__((visibility("default")));
extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len)
{
	(void)reent;
	if (fd == 1 || fd == 2)
	{
		// Use sceIoWrite directly — sceClibPrintf has no TTY callback on Vita3K
		sceIoWrite(1, ptr, len);
	}
	return len;
}

#define HEAP_SIZE (256 * 1024 * 1024)
#define SBRK_SIZE (4 * 1024 * 1024)
static char heap_mem[HEAP_SIZE] __attribute__((aligned(16)));
static uintptr_t heap_used = 0;

// Vita crt0 does NOT zero BSS — relies on VELF loader. Explicitly seed heap_used.
__attribute__((constructor(101))) static void _seed_heap_used(void) {
	heap_used = 0;
}

// Each allocation stores a size_t header just before the returned pointer.
// user_realloc uses this to memcpy old data to the new buffer.
// HEAP_HDR_SIZE is 8 bytes (not 4) to keep returned pointers 8-byte aligned
// for ARM ABI (required by CTSListBase, CTSQueue, int64, double, etc.)
#define HEAP_HDR_SIZE ((size_t)8)

extern "C" void *user_malloc(size_t n);
extern "C" void *malloc(size_t n) { return user_malloc(n); }

extern "C" int user_malloc_init(void) { return 0; }
extern "C" int user_malloc_finalize(void) { return 0; }

extern "C" void *user_malloc(size_t n);
extern "C" void user_free(void *p);

void *operator new(size_t n) { void *p = user_malloc(n); if (!p) abort(); return p; }
void *operator new[](size_t n) { void *p = user_malloc(n); if (!p) abort(); return p; }
void operator delete(void *p) noexcept { user_free(p); }
void operator delete[](void *p) noexcept { user_free(p); }
void operator delete(void *p, size_t) noexcept { user_free(p); }
void operator delete[](void *p, size_t) noexcept { user_free(p); }

extern "C" void *user_calloc(size_t nmemb, size_t size)
{
	size_t total = nmemb * size;
	void *p = user_malloc(total);
	if (p) memset(p, 0, total);
	return p;
}

extern "C" void *user_realloc(void *p, size_t n)
{
	if (!p) return user_malloc(n);
	if (n == 0) { return NULL; }
	// Read the old allocation size from the header (just before p)
	size_t old_size = *(size_t*)((uintptr_t)p - HEAP_HDR_SIZE);
	void *np = user_malloc(n);
	if (np) {
		size_t copy = (old_size < n) ? old_size : n;
		sceClibMemcpy(np, p, copy);
	}
	return np;
}

extern "C" void *user_memalign(size_t alignment, size_t size)
{
	(void)alignment;
	return user_malloc(size);
}

extern "C" void *user_reallocalign(void *p, size_t alignment, size_t size)
{
	(void)alignment;
	return user_realloc(p, size);
}

extern "C" size_t user_malloc_usable_size(void *p)
{
	(void)p;
	return 0;
}

extern "C" int user_malloc_for_tls_init(void) { return 0; }
extern "C" int user_malloc_for_tls_finalize(void) { return 0; }
extern "C" void *user_malloc_for_tls(size_t n) { return user_malloc(n); }
extern "C" void user_free_for_tls(void *p) { user_free(p); }

extern "C" void free(void *p) { user_free(p); }
extern "C" void *calloc(size_t nmemb, size_t sz) { return user_calloc(nmemb, sz); }
extern "C" void *realloc(void *p, size_t n) { return user_realloc(p, n); }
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
extern "C" void __malloc_lock(struct _reent *) {}
extern "C" void __malloc_unlock(struct _reent *) {}
extern "C" void __env_lock(struct _reent *) {}
extern "C" void __env_unlock(struct _reent *) {}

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

unsigned int _newlib_heap_size_user __attribute__((weak)) = 16 * 1024 * 1024;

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
static uintptr_t sbrk_brk = (uintptr_t)heap_mem;

extern "C" void *_sbrk_r(struct _reent *reent, ptrdiff_t incr) __attribute__((visibility("default")));
extern "C" void *_sbrk_r(struct _reent *reent, ptrdiff_t incr)
{
	(void)reent;
	uintptr_t old = sbrk_brk;
	if (incr < 0) return (void*)-1;
	uintptr_t new_brk = old + incr;
	if (new_brk > (uintptr_t)heap_mem + SBRK_SIZE) return (void*)-1;
	sbrk_brk = new_brk;
	return (void*)old;
}

extern "C" size_t vita_heap_used(void) {
	return heap_used;
}

extern "C" size_t vita_heap_avail(void) {
	size_t used = heap_used;
	size_t max_avail = HEAP_SIZE - SBRK_SIZE;
	return (used >= max_avail) ? 0 : (max_avail - used);
}

extern "C" void *user_malloc(size_t n)
{
	n = (n + 7) & ~(size_t)7;
	size_t total = n + HEAP_HDR_SIZE;
	uintptr_t base = (uintptr_t)heap_mem + SBRK_SIZE;
	uintptr_t offset = heap_used;
	if (offset + total > HEAP_SIZE - SBRK_SIZE) {
		void *caller = __builtin_return_address(0);
		sceClibPrintf("[VITA] OOM: heap_used=%u (%uMB) at malloc(%zu=0x%zX) caller=%p\n",
			(unsigned int)offset, (unsigned int)(offset >> 20), n, n, caller);
		return nullptr;
	}
	heap_used += total;
	*(size_t*)(base + offset) = n;
	return (void*)(base + offset + HEAP_HDR_SIZE);
}

extern "C" void user_free(void *p) { (void)p; }

extern "C" void __libc_init_array(void) {
	extern void (*__init_array_start[])(void);
	extern void (*__init_array_end[])(void);
	extern void _init(void);

	_init();

	size_t init_count = __init_array_end - __init_array_start;

	for (size_t i = 0; i < init_count; i++) {
		__init_array_start[i]();
	}
}

__attribute__((constructor(1000))) static void _vita_load_modules(void) {
	extern unsigned char __bss_start;
	extern unsigned char _end;
	sceClibPrintf("[VITA] heap_mem=%p &heap_used=%p heap_used_val=%u\n", heap_mem, &heap_used, (unsigned int)heap_used);
	sceClibPrintf("[VITA] heap_mem_size=%d SBRK_SIZE=%d bump_arena=%d\n",
		(int)HEAP_SIZE, (int)SBRK_SIZE, (int)(HEAP_SIZE - SBRK_SIZE));
	sceClibPrintf("[VITA] __bss_start=%p _end=%p bss_size=%d\n",
		&__bss_start, &_end, (int)((uintptr_t)&_end - (uintptr_t)&__bss_start));
	sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
	sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
}

extern "C" void _Exit(int status) {
	sceKernelExitProcess(status);
	while (1) { sceKernelDelayThread(0x7FFFFFFF); }
}

extern "C" void _exit(int status) { _Exit(status); }
extern "C" void exit(int status) { _Exit(status); }
extern "C" void abort(void) { _Exit(1); }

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

extern "C" void *SDL_malloc(size_t n) { return user_malloc(n); }
extern "C" void *SDL_calloc(size_t nmemb, size_t size) { return user_calloc(nmemb, size); }
extern "C" void *SDL_realloc(void *p, size_t n) { return user_realloc(p, n); }
extern "C" void SDL_free(void *p) { user_free(p); }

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

/* force rebuild */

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
