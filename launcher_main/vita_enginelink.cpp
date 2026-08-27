#ifdef PSVITA
#include "tier1/interface.h"
#include "engine_launcher_api.h"
// Forward decls to set g_pShaderShadow without pulling in the shaderapidx9
// header chain (which depends on IHardwareConfigInternal.h etc.)
struct IShaderShadow;
extern IShaderShadow *g_pShaderShadow;
IShaderShadow *ShaderShadow();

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

// Forward decls for g_pMaterialSystemHardwareConfig (defined in tier2)
struct IMaterialSystemHardwareConfig;
extern IMaterialSystemHardwareConfig *g_pMaterialSystemHardwareConfig;

// g_pHWConfig is the materialsystem copy that HardwareConfig() (in
// shaderapidx8_global.h) actually reads. It's renamed from
// g_pMaterialSystemHardwareConfig via common/staticlink/system.h MAKE_NAME_UNIQUE.
// Defined in cmaterialsystem.cpp.
struct IHardwareConfigInternal;
extern IHardwareConfigInternal *g_pHWConfig;

// g_pHardwareConfig is the static CHardwareConfig singleton from hardwareconfig.cpp
class CHardwareConfig;
extern CHardwareConfig *g_pHardwareConfig;

// Declared in shadershadowdx8.cpp -- calls Init() on the global g_ShaderShadow
// to set m_pHardwareConfig (which stays NULL otherwise since the normal device
// init path is skipped on Vita).
extern "C" void vita_shader_shadow_init(void);

// Ensure g_pShaderShadow and g_pMaterialSystemHardwareConfig are set before
// any shader snapshotting runs. On PC these get set in
// CShaderDeviceMgrDx8::SetMode(), but on Vita that path may not have run by
// the time InitStateSnapshots is called.
__attribute__((constructor(200)))
static void vita_ensure_shadow()
{
	// Set the hardware config in BOTH copies:
	//  - g_pMaterialSystemHardwareConfig (tier2, what CMaterialSystem writes via factory)
	//  - g_pHWConfig (materialsystem, what shaderapidx9 HardwareConfig() actually reads)
	// CHardwareConfig implements both IMaterialSystemHardwareConfig and
	// IHardwareConfigInternal, so the cast is safe.
	if (!g_pHWConfig)
	{
		g_pHWConfig = (IHardwareConfigInternal *)g_pHardwareConfig;
	}
	if (!g_pMaterialSystemHardwareConfig)
	{
		g_pMaterialSystemHardwareConfig = (IMaterialSystemHardwareConfig *)g_pHardwareConfig;
	}
	if (!g_pShaderShadow)
	{
		g_pShaderShadow = ShaderShadow();
	}
	// NOTE: do NOT call vita_shader_shadow_init() here. It calls
	// CShaderShadowDX8::Init() which caches m_pHardwareConfig, but the
	// CShaderShadowDX8 C++ constructor for the static g_ShaderShadow runs at
	// DEFAULT priority (65535) AFTER this constructor and re-zeroes
	// m_pHardwareConfig. Instead, CMaterialSystem::Connect() calls
	// vita_shader_shadow_init() at runtime after all static ctors have run.
}
#endif
