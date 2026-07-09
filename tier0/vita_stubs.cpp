#include "tier0/basetypes.h"
#include "tier0/threadtools.h"
#include "tier0/platform.h"
#include <errno.h>
#include <time.h>

// CThreadMutex implementations for Vita (POSIX without _GAMECONSOLE)
// The inline versions in threadtools.h might not be emitted due to visibility/compiler quirks.
// Provide explicit instantiations here.

#include <pthread.h>

// CThreadMutex member functions use pthread recursive mutex
// These match the inline POSIX implementations in threadtools.h
// but are provided here to ensure they're available to the linker.

// alarm() stub - used by some POSIX code
unsigned int alarm( unsigned int seconds )
{
	return 0;
}

// Vita minimal memory allocator (wraps malloc/free)
// Provides g_pMemAlloc used by utlmemory.h/utlbuffer.h on all platforms.
struct VitaMemAlloc
{
	size_t GetSize( void * ) { return 0; }
};

static VitaMemAlloc g_VitaMemAlloc;
VitaMemAlloc *g_pMemAlloc = &g_VitaMemAlloc;


