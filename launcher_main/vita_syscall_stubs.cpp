// Stubs for POSIX syscalls not available on Vita.
// Linkage (C vs C++) must match each function's declaration in the vitasdk headers.

#include <sys/types.h>
#include <sys/time.h>
#include <reent.h>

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

// exit wrapper - catches exit() calls from our object files
// Needed because exit() internally calls _exit() inside libc (our wrap wouldn't catch intra-libc calls)
extern "C" void __wrap_exit( int status )
{
	while ( 1 )
		;
}

// abort wrapper - catches abort() calls from our object files
// Needed because abort() calls _kill_r() directly (not through exit()), bypassing the exit wrapper
extern "C" void __wrap_abort( void )
{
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

// Direct override of _exit_r - prevents process exit from any caller.
// _exit_r is called by exit() and abort() paths; it would normally trap.
extern "C" void _exit_r( struct _reent *r, int rc )
{
	(void)r;
	(void)rc;
	while ( 1 )
		;
}
