// Copyright Epic Games, Inc. All Rights Reserved.

#include "RayTracingSettings.h"

#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "RHIGlobals.h"

namespace
{
	/**
	 *  Runtime half of the switch. Declared behind #if RHI_RAYTRACING in the
	 *  engine (RayTracingGeometryManager.cpp), so it can be missing entirely.
	 */
	IConsoleVariable* FindLiveSwitch()
	{
		return IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable"));
	}
}

bool SAOMMORayTracing::IsEnabled()
{
	if (!GConfig)
	{
		return false;
	}

	FString Value;
	if (!GConfig->GetString(ConfigSection, ConfigKey, Value, GEngineIni))
	{
		return false;
	}

	return Value.Equals(TEXT("True"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("1"));
}

bool SAOMMORayTracing::SetEnabled(bool bEnabled)
{
	const int32 Desired = bEnabled ? 1 : 0;
	bool bPersisted = true;

	if (GConfig)
	{
		// Merged view of DefaultEngine.ini + user layer. Flush() writes only
		// the difference against the on-disk layers to
		// Saved/Config/<Platform>/Engine.ini (FConfigBranch::IniPath), so the
		// repo standard in Config/DefaultEngine.ini stays untouched. The
		// engine re-applies the section to the CVars once during the next boot.
		GConfig->SetString(ConfigSection, ConfigKey, bEnabled ? TEXT("True") : TEXT("False"), GEngineIni);
		bPersisted = GConfig->Flush(false, GEngineIni);
	}

	// Live half: only meaningful when this session booted with ray tracing on
	// (ERayTracingMode::Dynamic). With r.RayTracing=0 at boot the engine never
	// builds RT pipelines, so the CVar is a documented no-op there and the
	// persisted value takes over on the next start. Skipped while no RHI is
	// up (commandlets, -nullrhi) because the engine callback recreates render
	// states.
	IConsoleVariable* LiveSwitch = FindLiveSwitch();
	if (LiveSwitch && GIsRHIInitialized && LiveSwitch->GetInt() != Desired)
	{
		LiveSwitch->Set(Desired, ECVF_SetByGameSetting);
	}

	return bPersisted;
}
