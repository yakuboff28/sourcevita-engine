#ifdef PSVITA

// Force-link references for statically-linked .o files.
// Without these extern references, the lazy linker skips .o files from .a archives
// that have no direct symbol references, which means their EXPOSE_SINGLE_INTERFACE_GLOBALVAR
// static initializers never run and their InterfaceReg entries are never registered.

// From soundemittersystembase.cpp
class CSoundEmitterSystemBase;
extern CSoundEmitterSystemBase g_SoundEmitterSystemBase;
static void *g_pVitaForceSoundEmitterLink = &g_SoundEmitterSystemBase;

// From SceneFileCache.cpp
class CSceneFileCache;
extern CSceneFileCache g_SceneFileCache;
static void *g_pVitaForceSceneFileCacheLink = &g_SceneFileCache;

// From cmaterialsystem.cpp
class CMaterialSystem;
extern CMaterialSystem g_MaterialSystem;
static void *g_pVitaForceMaterialSystemLink = &g_MaterialSystem;

// From studiorender.cpp
class CStudioRender;
extern CStudioRender g_StudioRender;
static void *g_pVitaForceStudioRenderLink = &g_StudioRender;

// From studiorendercontext.cpp — separate .o file with the EXPOSE_SINGLE_INTERFACE_GLOBALVAR
struct IStudioDataCache;
extern IStudioDataCache *g_pStudioDataCache;
static void *g_pVitaForceStudioRenderContextLink = &g_pStudioDataCache;

// From vphysics/physics_collide.cpp
class CPhysicsCollision;
extern CPhysicsCollision g_PhysicsCollision;
static void *g_pVitaForcePhysicsCollisionLink = &g_PhysicsCollision;

// From vphysics/physics_material.cpp
class CPhysicsSurfaceProps;
extern CPhysicsSurfaceProps g_SurfaceDatabase;
static void *g_pVitaForceSurfaceDatabaseLink = &g_SurfaceDatabase;

// From vphysics/main.cpp (static removed from CPhysicsInterface)
class CPhysicsInterface;
extern CPhysicsInterface g_MainDLLInterface;
static void *g_pVitaForcePhysicsInterfaceLink = &g_MainDLLInterface;

// From vguimatsurface/MatSystemSurface.cpp
class CMatSystemSurface;
extern CMatSystemSurface g_MatSystemSurface;
static void *g_pVitaForceMatSystemSurfaceLink = &g_MatSystemSurface;

// From inputsystem/inputsystem.cpp (static removed from CInputSystem)
class CInputSystem;
extern CInputSystem g_InputSystem;
static void *g_pVitaForceInputSystemLink = &g_InputSystem;

#endif