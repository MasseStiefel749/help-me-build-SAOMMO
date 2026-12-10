// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RayTracingSettings.h"

#if WITH_AUTOMATION_TESTS

/**
 *  Row 39a persistence contract: the pause-menu ray tracing switch has to land
 *  in the user config layer (the next-boot path the engine reads back through
 *  GEngineIni) and must never touch the repo standard in
 *  Config/DefaultEngine.ini. The round trip is undone before the test ends.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMORayTracingPersistenceTest,
	"SAOMMOnew.Config.RayTracingPersistence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMORayTracingPersistenceTest::RunTest(const FString& Parameters)
{
	if (!GConfig)
	{
		AddError(TEXT("GConfig is not available in this context."));
		return false;
	}

	// 1) The switch exists in the merged view, so DefaultEngine.ini keeps
	//    defining it (row 39a(a): project default off).
	FString Merged;
	TestTrue(TEXT("r.RayTracing is defined in the merged engine config"),
		GConfig->GetString(SAOMMORayTracing::ConfigSection, SAOMMORayTracing::ConfigKey, Merged, GEngineIni));

	// The exact file the engine flushes to is the branch's own final path.
	FConfigBranch* Branch = GConfig->FindBranch(FName(TEXT("Engine")), GEngineIni);
	if (!TestNotNull(TEXT("Engine config branch exists"), Branch))
	{
		return false;
	}
	const FString UserIni = Branch->IniPath;
	AddInfo(FString::Printf(TEXT("user layer: %s"), *UserIni));

	const bool bOriginal = SAOMMORayTracing::IsEnabled();

	// 2) Toggle on: merged view flips and the user layer carries the override.
	const bool bFlushed = SAOMMORayTracing::SetEnabled(true);
	TestTrue(TEXT("config flush reports success"), bFlushed);
	TestTrue(TEXT("merged view reports ray tracing on after SetEnabled(true)"),
		SAOMMORayTracing::IsEnabled());
	TestTrue(TEXT("user layer file exists after the toggle"), FPaths::FileExists(UserIni));

	FString UserContents;
	if (TestTrue(TEXT("user layer file is readable"),
		FFileHelper::LoadFileToString(UserContents, *UserIni)))
	{
		TestTrue(TEXT("user layer file overrides r.RayTracing"),
			UserContents.Contains(TEXT("r.RayTracing=True")));
		// Flush() must write the diff against the on-disk layers only. A full
		// dump of the merged Engine.ini would be orders of magnitude larger
		// and would pin every engine setting at user level.
		TestTrue(TEXT("user layer stays a small override, not a config dump"),
			UserContents.Len() < 16 * 1024);
	}

	// 3) The repo standard is untouched - the toggle may only write the user
	//    layer.
	const FString ProjectIni = FPaths::ProjectConfigDir() / TEXT("DefaultEngine.ini");
	FString ProjectContents;
	if (TestTrue(TEXT("project DefaultEngine.ini is readable"),
		FFileHelper::LoadFileToString(ProjectContents, *ProjectIni)))
	{
		TestTrue(TEXT("project default stays r.RayTracing=False"),
			ProjectContents.Contains(TEXT("r.RayTracing=False")));
	}

	// 4) Round trip: restore the original state so later tests and the next
	//    run start from the repo default.
	SAOMMORayTracing::SetEnabled(bOriginal);
	TestTrue(TEXT("merged view restored after the round trip"),
		SAOMMORayTracing::IsEnabled() == bOriginal);

	if (!bOriginal && FPaths::FileExists(UserIni))
	{
		FString Restored;
		if (FFileHelper::LoadFileToString(Restored, *UserIni))
		{
			TestFalse(TEXT("stale r.RayTracing=True override is gone again"),
				Restored.Contains(TEXT("r.RayTracing=True")));
		}
	}

	return true;
}

#endif // WITH_AUTOMATION_TESTS
