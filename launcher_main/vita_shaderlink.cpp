#ifdef PSVITA

// Force-link the shaderapidx9 library by referencing symbols defined only in
// shaderapidx9 (not in shaderapiempty). g_pShaderDeviceMgrDx8 is defined in
// shaderdevicedx8.cpp which is part of the shaderapidx9 target.
// This pulls in EXPOSE_SINGLE_INTERFACE_GLOBALVAR registrations for
// IShaderDeviceMgr, IMaterialSystemHardwareConfig, IShaderAPI,
// IShaderDevice, IShaderShadow via the .o files in shaderapidx9.

struct CShaderDeviceMgrDx8;
extern CShaderDeviceMgrDx8* g_pShaderDeviceMgrDx8;
static void* const g_VitaForceShaderLink = (void*)&g_pShaderDeviceMgrDx8;

#endif
