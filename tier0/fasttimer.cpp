//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "pch_tier0.h"

#include <stdio.h>
#include "tier0/fasttimer.h"

// g_dwClockSpeed is only exported for backwards compatibility.
PLATFORM_INTERFACE unsigned long g_dwClockSpeed;

uint64 g_ClockSpeed;	// Clocks/sec
// Storing CPU clock speed in a 32-bit variable is dangerous and can already overflow
// on some CPUs. This variable is deprecated.
unsigned long g_dwClockSpeed;
#if defined( _X360 ) && defined( _CERT )
unsigned long g_dwFakeFastCounter;
#endif
double g_ClockSpeedMicrosecondsMultiplier;
double g_ClockSpeedMillisecondsMultiplier;
double g_ClockSpeedSecondsMultiplier;

// Constructor init the clock speed.
CClockSpeedInit g_ClockSpeedInit CONSTRUCT_EARLY;

void CClockSpeedInit::Init()
{
	// Use inline asm to get variable addresses — bypasses GOT.
	// At constructor(101) time the kernel hasn't processed SCE_RELA yet,
	// so GOT entries contain garbage → data abort.
	uint64 *pClockSpeed;
	unsigned long *pdwClockSpeed;
	double *pMicro, *pMilli, *pSec;
	asm("ldr %0, =g_ClockSpeed" : "=r"(pClockSpeed));
	asm("ldr %0, =g_dwClockSpeed" : "=r"(pdwClockSpeed));
	asm("ldr %0, =g_ClockSpeedMicrosecondsMultiplier" : "=r"(pMicro));
	asm("ldr %0, =g_ClockSpeedMillisecondsMultiplier" : "=r"(pMilli));
	asm("ldr %0, =g_ClockSpeedSecondsMultiplier" : "=r"(pSec));

	const CPUInformation& cpuinfo = *GetCPUInformation();

	*pClockSpeed = cpuinfo.m_Speed;

	// cycle counter runs as doc'd at 1/64 Xbox 3.2GHz clock speed, thus 50 Mhz
	if ( IsX360() )
	{
		*pClockSpeed /= 64L;
	}

	// Avoid integer overflow when writing to g_dwClockSpeed
	if ( *pClockSpeed <= ULONG_MAX )
		*pdwClockSpeed = (unsigned long)*pClockSpeed;
	else
		*pdwClockSpeed = ULONG_MAX;

	*pMicro = 1000000.0 / (double)*pClockSpeed;
	*pMilli = 1000.0 / (double)*pClockSpeed;
	*pSec = 1.0 / (double)*pClockSpeed;
}
