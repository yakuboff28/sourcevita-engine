#ifdef PSVITA
#include "tier1/interface.h"
#include "engine_launcher_api.h"

// Forward declaration of the engine singleton from engine/sys_dll2.cpp
// Referencing this symbol forces the linker to include sys_dll2.o from
// libengine.a, which also pulls in its static InterfaceReg initializer
// (EXPOSE_SINGLE_INTERFACE_GLOBALVAR). Without this, CreateInterface()
// would not find the engine interface.
class CEngineAPI;
extern CEngineAPI s_EngineAPI;

// Dummy pointer — the extern decl alone is enough for the linker to resolve,
// but a reference in code ensures the object file is pulled in.
static void *g_pVitaForceEngineLink = &s_EngineAPI;
#endif
