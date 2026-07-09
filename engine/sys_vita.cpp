#include "tier0/platform.h"
#include "tier0/dbg.h"
#include "tier1/strtools.h"
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <psp2/appmgr.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <time.h>

char g_szVitaCommandLine[256] = "";

char *Plat_GetCommandLineA()
{
	if (!g_szVitaCommandLine[0])
	{
		char buf[256];
		sceAppMgrGetAppParam(buf, sizeof(buf));
		Q_strncpy(g_szVitaCommandLine, buf, sizeof(g_szVitaCommandLine));
	}
	return g_szVitaCommandLine;
}

double Plat_FloatTime()
{
	static uint64 start = 0;
	uint64 now = sceKernelGetProcessTimeWide();
	if (start == 0)
		start = now;
	return (double)(now - start) / 1000000.0;
}

uint32 Plat_MSTime()
{
	return (uint32)(Plat_FloatTime() * 1000.0);
}

void Sys_Error(const char *msg)
{
	sceClibPrintf("[VITA] Sys_Error(%s) called\n", msg ? msg : "NULL");
	Error(msg);
	sceClibPrintf("[VITA] Error(msg) returned, now calling sceKernelExitProcess(1)\n");
	sceKernelExitProcess(1);
}

void Plat_ExitProcess(int nCode)
{
	sceClibPrintf("[VITA] Plat_ExitProcess(%d) called\n", nCode);
	sceKernelExitProcess(nCode);
}
