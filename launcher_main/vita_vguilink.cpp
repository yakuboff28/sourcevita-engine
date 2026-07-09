#ifdef PSVITA
// Forward declarations of vgui2 classes (defined locally in their .cpp files)
class CVGui;
class CInputSystem;
class CLocalizedStringTable;
class CSchemeManager;
class CSystem;

// Global variables from vgui2/src/*.cpp that anchor each .o file
extern CVGui g_VGui;                        // vgui.cpp        → IVGui
extern CInputSystem g_Input;                // InputWin32.cpp  → IInput, IInputInternal
extern CLocalizedStringTable g_StringTable;  // LocalizedStringTable.cpp → ILocalize
extern CSchemeManager g_Scheme;             // Scheme.cpp      → ISchemeManager
extern CSystem g_System;                    // system_posix.cpp → ISystem
extern void *g_pVPanelWrapperForceLink;       // VPanelWrapper.cpp → IPanel (anchor added for static build)

// Referencing each symbol forces the linker to include the corresponding .o
// file from libvgui2.a, which brings in its EXPOSE_SINGLE_INTERFACE_GLOBALVAR
// /EXPOSE_SINGLE_INTERFACE InterfaceReg registration at static init time.
static void *g_pVitaForceVGuiLink       = &g_VGui;
static void *g_pVitaForceInputLink      = &g_Input;
static void *g_pVitaForceLocalizeLink   = &g_StringTable;
static void *g_pVitaForceSchemeLink     = &g_Scheme;
static void *g_pVitaForceSystemLink     = &g_System;
static void *g_pVitaForcePanelLink      = &g_pVPanelWrapperForceLink;
#endif
