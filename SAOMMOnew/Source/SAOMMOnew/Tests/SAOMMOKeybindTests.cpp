// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "KeybindSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"

#if WITH_AUTOMATION_TESTS

namespace SAOMMOKeybindTest
{
	/**
	 *  Snapshot of the player's persisted bindings: every test starts from a
	 *  known state (ResetToDefaults) and hands the user config back untouched
	 *  at scope exit, like the RayTracing roundtrip test does.
	 */
	struct FKeybindScope
	{
		TMap<FName, FKey> Original;

		FKeybindScope()
		{
			for (const SAOMMOKeybinds::FBinding& Binding : SAOMMOKeybinds::GetRegistry())
			{
				Original.Add(Binding.Id, SAOMMOKeybinds::GetKey(Binding.Id));
			}
		}

		~FKeybindScope()
		{
			for (const TPair<FName, FKey>& Pair : Original)
			{
				SAOMMOKeybinds::SetKey(Pair.Key, Pair.Value);
			}
			SAOMMOKeybinds::SaveToConfig();
		}
	};
}

/**
 *  Registry contract: every rebindable action has exactly one stable id, a
 *  menu label and the default the game shipped with (the values the input
 *  audit reports for the fallback mapping).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOKeybindDefaultsTest,
	"SAOMMOnew.Input.KeybindDefaults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOKeybindDefaultsTest::RunTest(const FString& Parameters)
{
	const TArray<SAOMMOKeybinds::FBinding>& Registry = SAOMMOKeybinds::GetRegistry();
	TestEqual(TEXT("Six rebindable rows"), Registry.Num(), 6);

	TSet<FName> Ids;
	for (const SAOMMOKeybinds::FBinding& Binding : Registry)
	{
		Ids.Add(Binding.Id);
		TestTrue(*FString::Printf(TEXT("%s: default key is valid"), *Binding.Id.ToString()),
			Binding.Default.IsValid() && Binding.Default != EKeys::Invalid);
		TestFalse(*FString::Printf(TEXT("%s: label is not empty"), *Binding.Id.ToString()),
			Binding.Label.IsEmpty());
	}
	TestEqual(TEXT("Ids are unique"), Ids.Num(), Registry.Num());

	// Shipped defaults (must match BuildFallbackMapping / input_audit.py).
	TestTrue(TEXT("Sprint default = LeftShift"), SAOMMOKeybinds::GetDefaultKey(TEXT("Sprint")) == EKeys::LeftShift);
	TestTrue(TEXT("Jump default = SpaceBar"), SAOMMOKeybinds::GetDefaultKey(TEXT("Jump")) == EKeys::SpaceBar);
	TestTrue(TEXT("Attack default = LeftMouseButton"), SAOMMOKeybinds::GetDefaultKey(TEXT("Attack")) == EKeys::LeftMouseButton);
	TestTrue(TEXT("Interact default = E"), SAOMMOKeybinds::GetDefaultKey(TEXT("Interact")) == EKeys::E);
	TestTrue(TEXT("Inventory default = I"), SAOMMOKeybinds::GetDefaultKey(TEXT("Inventory")) == EKeys::I);
	TestTrue(TEXT("ToggleCamera default = V"), SAOMMOKeybinds::GetDefaultKey(TEXT("ToggleCamera")) == EKeys::V);

	// Unknown ids must never resolve to a usable key.
	TestTrue(TEXT("Unknown id -> Invalid"), SAOMMOKeybinds::GetKey(TEXT("DoesNotExist")) == EKeys::Invalid);
	return true;
}

/**
 *  Persistence contract (ADR-019): a changed binding lands in the user layer
 *  of GEngineIni, survives a config re-read, rejects reserved keys, and
 *  ResetToDefaults puts every row back on its shipped default.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOKeybindPersistenceTest,
	"SAOMMOnew.Input.KeybindPersistence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOKeybindPersistenceTest::RunTest(const FString& Parameters)
{
	if (!GConfig)
	{
		AddError(TEXT("GConfig is not available in this context."));
		return false;
	}

	SAOMMOKeybindTest::FKeybindScope Scope;
	SAOMMOKeybinds::ResetToDefaults();

	TestTrue(TEXT("SetKey accepts B"),
		SAOMMOKeybinds::SetKey(TEXT("Jump"), EKeys::B) == SAOMMOKeybinds::ESetKeyResult::Ok);
	TestTrue(TEXT("in-memory value is B"), SAOMMOKeybinds::GetKey(TEXT("Jump")) == EKeys::B);

	FString Stored;
	TestTrue(TEXT("value written to GEngineIni"),
		GConfig->GetString(TEXT("SAOMMO.Keybinds"), TEXT("Jump"), Stored, GEngineIni));
	TestEqual(TEXT("stored value is the key name"), Stored, FString(TEXT("B")));

	// Force a full re-read: the next boot path has to see the same value.
	SAOMMOKeybinds::LoadFromConfig();
	TestTrue(TEXT("reload keeps B"), SAOMMOKeybinds::GetKey(TEXT("Jump")) == EKeys::B);

	// Reserved keys are rejected and leave the stored value alone.
	TestTrue(TEXT("Escape rejected"),
		SAOMMOKeybinds::SetKey(TEXT("Jump"), EKeys::Escape) == SAOMMOKeybinds::ESetKeyResult::InvalidKey);
	TestTrue(TEXT("C rejected"),
		SAOMMOKeybinds::SetKey(TEXT("Jump"), EKeys::C) == SAOMMOKeybinds::ESetKeyResult::InvalidKey);
	TestTrue(TEXT("still B after rejects"), SAOMMOKeybinds::GetKey(TEXT("Jump")) == EKeys::B);

	SAOMMOKeybinds::ResetToDefaults();
	TestTrue(TEXT("reset restores SpaceBar"), SAOMMOKeybinds::GetKey(TEXT("Jump")) == EKeys::SpaceBar);
	TestTrue(TEXT("reset restores every row"),
		SAOMMOKeybinds::GetKey(TEXT("Sprint")) == SAOMMOKeybinds::GetDefaultKey(TEXT("Sprint")) &&
		SAOMMOKeybinds::GetKey(TEXT("Inventory")) == SAOMMOKeybinds::GetDefaultKey(TEXT("Inventory")));

	return true;
}

/**
 *  Conflict contract (ADR-019): duplicates are allowed everywhere except on
 *  the inventory row (its key is routed outside the mapping contexts), and
 *  FindConflicts reports them so the menu can warn.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOKeybindConflictTest,
	"SAOMMOnew.Input.KeybindConflicts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOKeybindConflictTest::RunTest(const FString& Parameters)
{
	SAOMMOKeybindTest::FKeybindScope Scope;
	SAOMMOKeybinds::ResetToDefaults();

	// Interact defaults to E, so the inventory row may not take it over.
	TestTrue(TEXT("Inventory = Interact key rejected"),
		SAOMMOKeybinds::SetKey(TEXT("Inventory"), EKeys::E) == SAOMMOKeybinds::ESetKeyResult::InventoryConflict);
	TestTrue(TEXT("Inventory still I"), SAOMMOKeybinds::GetKey(TEXT("Inventory")) == EKeys::I);

	// Duplicates on ordinary rows are allowed but reported.
	TestTrue(TEXT("Attack = SpaceBar accepted"),
		SAOMMOKeybinds::SetKey(TEXT("Attack"), EKeys::SpaceBar) == SAOMMOKeybinds::ESetKeyResult::Ok);
	const TArray<FName> Conflicts = SAOMMOKeybinds::FindConflicts(TEXT("Attack"), EKeys::SpaceBar);
	TestTrue(TEXT("Jump reported as conflict"), Conflicts.Contains(FName(TEXT("Jump"))));

	// ...and they still block the inventory row, which must stay unique.
	TestTrue(TEXT("Inventory = duplicated key rejected"),
		SAOMMOKeybinds::SetKey(TEXT("Inventory"), EKeys::SpaceBar) == SAOMMOKeybinds::ESetKeyResult::InventoryConflict);
	TestTrue(TEXT("Inventory = free key accepted"),
		SAOMMOKeybinds::SetKey(TEXT("Inventory"), EKeys::F) == SAOMMOKeybinds::ESetKeyResult::Ok);
	TestTrue(TEXT("no conflict for a free key"), SAOMMOKeybinds::FindConflicts(TEXT("Inventory"), EKeys::F).IsEmpty());

	// Unknown ids are refused before any validation.
	TestTrue(TEXT("unknown id refused"),
		SAOMMOKeybinds::SetKey(TEXT("DoesNotExist"), EKeys::F) == SAOMMOKeybinds::ESetKeyResult::UnknownBinding);
	return true;
}

/**
 *  Apply contract (ADR-019): ApplyKeyToAction rewrites exactly the requested
 *  mapping (occurrence separates the two IA_Interact rows) and leaves every
 *  other mapping and unknown/null targets untouched - this is the mutation
 *  RefreshKeybinds() performs on the live contexts before the rebuild.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOKeybindContextMutationTest,
	"SAOMMOnew.Input.KeybindContextMutation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOKeybindContextMutationTest::RunTest(const FString& Parameters)
{
	SAOMMOKeybindTest::FKeybindScope Scope;
	SAOMMOKeybinds::ResetToDefaults();

	UInputMappingContext* Context = NewObject<UInputMappingContext>(GetTransientPackage());
	UInputAction* SharedAction = NewObject<UInputAction>(GetTransientPackage());
	UInputAction* OtherAction = NewObject<UInputAction>(GetTransientPackage());
	if (!TestNotNull(TEXT("context created"), Context) ||
		!TestNotNull(TEXT("shared action created"), SharedAction) ||
		!TestNotNull(TEXT("other action created"), OtherAction))
	{
		return false;
	}

	Context->MapKey(SharedAction, EKeys::Q);
	Context->MapKey(SharedAction, EKeys::R);
	Context->MapKey(OtherAction, EKeys::T);
	TestEqual(TEXT("three mappings"), Context->GetMappings().Num(), 3);

	// Occurrence 0 = world interaction row, occurrence 1 = inventory row.
	SAOMMOKeybinds::ApplyKeyToAction(Context, SharedAction, TEXT("Interact"), 0);
	TestTrue(TEXT("first mapping follows the interact row"), Context->GetMapping(0).Key == EKeys::E);
	TestTrue(TEXT("second mapping untouched"), Context->GetMapping(1).Key == EKeys::R);

	SAOMMOKeybinds::ApplyKeyToAction(Context, SharedAction, TEXT("Inventory"), 1);
	TestTrue(TEXT("second mapping follows the inventory row"), Context->GetMapping(1).Key == EKeys::I);
	TestTrue(TEXT("first mapping still the interact key"), Context->GetMapping(0).Key == EKeys::E);

	SAOMMOKeybinds::ApplyKeyToAction(Context, OtherAction, TEXT("Jump"));
	TestTrue(TEXT("other action follows the jump row"), Context->GetMapping(2).Key == EKeys::SpaceBar);

	// Null targets and unknown ids must never corrupt the context.
	SAOMMOKeybinds::ApplyKeyToAction(nullptr, OtherAction, TEXT("Jump"));
	SAOMMOKeybinds::ApplyKeyToAction(Context, nullptr, TEXT("Jump"));
	SAOMMOKeybinds::ApplyKeyToAction(Context, OtherAction, TEXT("DoesNotExist"));
	SAOMMOKeybinds::ApplyKeyToAction(Context, SharedAction, TEXT("Interact"), 7);
	TestEqual(TEXT("still three mappings"), Context->GetMappings().Num(), 3);
	TestTrue(TEXT("untouched mapping kept its key"), Context->GetMapping(2).Key == EKeys::SpaceBar);
	return true;
}

#endif // WITH_AUTOMATION_TESTS
