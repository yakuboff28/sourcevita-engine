#ifdef PSVITA
#include "datacache/idatacache.h"
#include "datacache/imdlcache.h"

// Forward declarations of the datacache globals from datacache/datacache.cpp and
// datacache/mdlcache.cpp. Referencing these symbols forces the linker to include
// the object files from libdatacache.a, which registers IDataCache, IMDLCache,
// and IStudioDataCache interfaces via EXPOSE_SINGLE_INTERFACE_GLOBALVAR at
// static init time. Without this, CreateInterface() would not find these
// critical cache interfaces and g_pMDLCache/g_pDataCache remain NULL.

// From datacache.cpp
class CDataCache;
extern CDataCache g_DataCache;

// From mdlcache.cpp
class CMDLCache;
extern CMDLCache g_MDLCache;

static void *g_pVitaForceDataCacheLink = &g_DataCache;
static void *g_pVitaForceMDLCacheLink = &g_MDLCache;
#endif
