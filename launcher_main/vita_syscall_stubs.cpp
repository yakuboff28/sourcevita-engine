// Stubs for POSIX syscalls not available on Vita.
// Linkage (C vs C++) must match each function's declaration in the vitasdk headers.

#include <sys/types.h>
#include <sys/time.h>
#include <sys/reent.h>
#include <stdarg.h>
#include <string.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>

// getrusage - used by engine/baseserver.cpp for CPU usage
// Declared in <sys/resource.h> WITHOUT extern "C" wrapping => C++ linkage
struct rusage
{
	struct timeval ru_utime;
	struct timeval ru_stime;
};

int getrusage( int who, struct rusage *usage )
{
	if ( usage )
	{
		usage->ru_utime.tv_sec = 0;
		usage->ru_utime.tv_usec = 0;
		usage->ru_stime.tv_sec = 0;
		usage->ru_stime.tv_usec = 0;
	}
	return 0;
}

// getpwuid - used by engine/host_phonehome.cpp
// Declared in <pwd.h> WITH extern "C" wrapping => C linkage
extern "C"
struct passwd *getpwuid( uid_t uid )
{
	return NULL;
}

// futimes - used by public/XUnzip.cpp
// Declared in <sys/time.h> WITH extern "C" wrapping => C linkage (via __BEGIN_DECLS)
int futimes( int fd, const struct timeval tv[2] )
{
	return 0;
}

// exit wrapper - catches exit() calls from all .o files,
// then routes through our _Exit handler (which logs + exits cleanly).
extern "C" void __wrap_exit( int status )
{
	extern void _Exit(int);
	_Exit(status);
	while ( 1 )
		;
}

// abort wrapper - catches abort() calls from all .o files,
// then routes through our _Exit handler.
extern "C" void vita_log_flush(void);
extern "C" void __wrap_abort( void )
{
	vita_log_flush();
	extern void _Exit(int);
	_Exit(1);
	while ( 1 )
		;
}

// Sys_Error wrapper - catches engine error calls, logs message, then exits.
extern "C" void __wrap_Sys_Error( const char *fmt, ... )
{
	char buf[512];
	va_list args;
	va_start(args, fmt);
	sceClibVsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	SceUID fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
	if (fd >= 0) {
		sceIoWrite(fd, "[VITA] Sys_Error: ", 18);
		sceIoWrite(fd, buf, sceClibStrnlen(buf, 512));
		sceIoWrite(fd, "\n", 1);
		sceIoSyncByFd(fd, 0);
		sceIoClose(fd);
	}
	extern void _Exit(int);
	_Exit(100);
	while ( 1 )
		;
}

// Direct override of _kill_r - catches ALL call paths (exit, abort, raise, kill, _exit)
// regardless of whether they originate from our .o files or SceLibc shared library.
// The newlib stub calls __builtin_trap() which causes udf #0xff crash.
// By defining this as a strong symbol, we override the weak newlib default.
extern "C" int _kill_r( struct _reent *r, int pid, int sig )
{
	(void)r;
	(void)pid;
	(void)sig;
	return 0;  // Pretend signal was delivered successfully
}

// Direct override of _exit_r - routes through our _Exit handler.
// _exit_r is called by exit() and abort() paths from newlib.
extern "C" void _exit_r( struct _reent *r, int rc )
{
	(void)r;
	extern void _Exit(int);
	_Exit(rc);
	while ( 1 )
		;
}

// ---- taihen stubs (libSceShaccCgExt references these, we don't use extensions) ----

extern "C" {

typedef struct { int dummy; } tai_hook_t;
typedef struct { int dummy; } tai_module_info_t;

int taiGetModuleInfo(const char *name, tai_module_info_t *info) { (void)name; (void)info; return -1; }
int taiHookFunctionOffsetForUser(tai_hook_t **p_hook, tai_module_info_t *info, unsigned int module_nid, unsigned int func_nid, unsigned int offset, const void *target_func, void **pp_original) {
	(void)p_hook; (void)info; (void)module_nid; (void)func_nid; (void)offset; (void)target_func; (void)pp_original; return -1;
}
int taiHookRelease(tai_hook_t *hook, tai_module_info_t *info) { (void)hook; (void)info; return -1; }
int taiInjectDataForUser(tai_module_info_t *info, unsigned int module_nid, unsigned int func_nid, unsigned int offset, const void *data, unsigned int size) {
	(void)info; (void)module_nid; (void)func_nid; (void)offset; (void)data; (void)size; return -1;
}
int taiInjectRelease(tai_module_info_t *info) { (void)info; return -1; }

}

// ---- pthread wrappers (single-threaded Vita, all no-ops) ----

extern "C" {

int __wrap_pthread_mutex_init(void *m, const void *a) { (void)m; (void)a; return 0; }
int __wrap_pthread_mutex_destroy(void *m) { (void)m; return 0; }
int __wrap_pthread_mutex_lock(void *m) { (void)m; return 0; }
int __wrap_pthread_mutex_trylock(void *m) { (void)m; return 0; }
int __wrap_pthread_mutex_unlock(void *m) { (void)m; return 0; }
int __wrap_pthread_create(void *t, const void *a, void *(*fn)(void*), void *arg) { (void)t; (void)a; (void)fn; (void)arg; return 0; }
int __wrap_pthread_join(void *t, void **v) { (void)t; (void)v; return 0; }
int __wrap_pthread_cond_init(void *c, const void *a) { (void)c; (void)a; return 0; }
int __wrap_pthread_cond_destroy(void *c) { (void)c; return 0; }
int __wrap_pthread_cond_wait(void *c, void *m) { (void)c; (void)m; return 0; }
int __wrap_pthread_cond_signal(void *c) { (void)c; return 0; }
int __wrap_pthread_cond_broadcast(void *c) { (void)c; return 0; }
int __wrap_pthread_cond_timedwait(void *c, void *m, const void *t) { (void)c; (void)m; (void)t; return 0; }
int __wrap_pthread_rwlock_rdlock(void *rw) { (void)rw; return 0; }
int __wrap_pthread_rwlock_wrlock(void *rw) { (void)rw; return 0; }
int __wrap_pthread_rwlock_unlock(void *rw) { (void)rw; return 0; }
int __wrap_pthread_rwlock_init(void *rw, const void *a) { (void)rw; (void)a; return 0; }
int __wrap_pthread_rwlock_destroy(void *rw) { (void)rw; return 0; }
int __wrap_pthread_attr_init(void *a) { (void)a; return 0; }
int __wrap_pthread_attr_destroy(void *a) { (void)a; return 0; }
int __wrap_pthread_attr_setstacksize(void *a, size_t s) { (void)a; (void)s; return 0; }
int __wrap_pthread_setname_np(void *t, const char *n) { (void)t; (void)n; return 0; }

}
