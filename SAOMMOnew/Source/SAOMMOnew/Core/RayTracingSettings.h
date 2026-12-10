// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 *  Project-level ray tracing switch (backlog row 39a). The renderer reads
 *  r.RayTracing exactly once while the engine boots
 *  (LaunchEngineLoop -> ApplyCVarSettingsFromIni -> RenderUtilsInit), so the
 *  persisted value in [/Script/Engine.RendererSettings] decides the *next*
 *  start - the same restart semantics URendererSettings::bEnableRayTracing is
 *  declared with (ConfigRestartRequired). The live half
 *  (r.RayTracing.Enable) only changes anything in sessions that booted with
 *  ray tracing on (r.RayTracing=1 + r.RayTracing.EnableOnDemand=1 ->
 *  ERayTracingMode::Dynamic); see SetEnabled().
 */
namespace SAOMMORayTracing
{
	/** Section/key pair the engine applies at boot; kept next to the code that writes it. */
	inline constexpr const TCHAR* ConfigSection = TEXT("/Script/Engine.RendererSettings");
	inline constexpr const TCHAR* ConfigKey = TEXT("r.RayTracing");

	/** Effective switch from the merged config view (project default + user layer). */
	bool IsEnabled();

	/**
	 *  Persists the switch for the next boot and, where the engine allows it,
	 *  applies it to the running session.
	 *  @return false if the config layer could not be written.
	 */
	bool SetEnabled(bool bEnabled);
}
