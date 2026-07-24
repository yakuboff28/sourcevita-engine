#ifdef PSVITA

// Force-link shaderapidx9 by referencing extern pointer globals from its .o files.
// Without these, the lazy linker skips .a .o files that have no direct references,
// and their EXPOSE_SINGLE_INTERFACE_GLOBALVAR registrations never run.

// From shaderapidx8.cpp — also pulls in g_ShaderAPIDX8 + EXPOSE_SINGLE_INTERFACE_GLOBALVAR
class IShaderAPIDX8;
extern IShaderAPIDX8 *g_pShaderAPIDX8;
static void* const g_VitaForceShaderAPILink = (void*)&g_pShaderAPIDX8;

// From shaderdevicedx8.cpp — pulls in g_ShaderDeviceMgrDx8 + EXPOSE_SINGLE_INTERFACE_GLOBALVAR
class CShaderDeviceMgrDx8;
extern CShaderDeviceMgrDx8* g_pShaderDeviceMgrDx8;
static void* const g_VitaForceShaderDeviceMgrLink = (void*)&g_pShaderDeviceMgrDx8;

// From shadershadowdx8.cpp — pulls in g_ShaderShadow + EXPOSE_SINGLE_INTERFACE_GLOBALVAR
class IShaderShadowDX8;
extern IShaderShadowDX8 *g_pShaderShadowDx8;
static void* const g_VitaForceShaderShadowLink = (void*)&g_pShaderShadowDx8;

// From hardwareconfig.cpp — pulls in CHardwareConfig + EXPOSE_SINGLE_INTERFACE_GLOBALVAR
class CHardwareConfig;
extern CHardwareConfig *g_pHardwareConfig;
static void* const g_VitaForceHardwareConfigLink = (void*)&g_pHardwareConfig;

#endif
