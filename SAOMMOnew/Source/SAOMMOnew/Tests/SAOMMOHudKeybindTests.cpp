// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Components/TextBlock.h"
#include "KeybindSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "UI/PlayerHudWidget.h"

#if WITH_AUTOMATION_TESTS

namespace SAOMMOHudKeybindTest
{
	/**
	 *  Snapshot of the persisted bindings (same shape as SAOMMOKeybindTests):
	 *  every case starts on the shipped defaults and hands the user config
	 *  back untouched at scope exit.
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
 *  ADR-019 §G: the HUD used to name E / I / V / Shift / LMB literally, which
 *  became wrong the moment those rows were rebindable. The equipment title
 *  and the control-hints line must be built from KeybindSettings - at first
 *  paint AND after a live rebind - so the player is never told a key the game
 *  no longer listens to.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOHudKeybindHintsTest,
	"SAOMMOnew.UI.HudControlHintsFollowKeybinds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOHudKeybindHintsTest::RunTest(const FString& Parameters)
{
	if (!GConfig)
	{
		AddError(TEXT("GConfig is not available in this context."));
		return false;
	}

	SAOMMOHudKeybindTest::FKeybindScope Scope;
	SAOMMOKeybinds::ResetToDefaults();

	UPlayerHudWidget* Hud = NewObject<UPlayerHudWidget>();
	if (!TestNotNull(TEXT("HUD created"), Hud))
	{
		return false;
	}

	// The call that used to show a stale literal: RebuildWidget builds the
	// tree (and the title) before any paint.
	Hud->TakeWidget();
	UTextBlock* Title = Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("InvTitle")));
	if (!TestNotNull(TEXT("equipment title exists after TakeWidget"), Title))
	{
		return false;
	}

	const FString Interact = SAOMMOKeybinds::GetKey(TEXT("Interact")).GetDisplayName().ToString();
	const FString Inventory = SAOMMOKeybinds::GetKey(TEXT("Inventory")).GetDisplayName().ToString();

	TestEqual(TEXT("title names the shipped keys"),
		Title->GetText().ToString(),
		FString::Printf(TEXT("EQUIPMENT  (%s / %s to close)"), *Interact, *Inventory));
	TestTrue(TEXT("hint line names the interact key"), Hud->GetControlHintsLine().Contains(Interact));
	TestTrue(TEXT("hint line names the inventory key"), Hud->GetControlHintsLine().Contains(Inventory));
	TestFalse(TEXT("hint line is built"), Hud->GetControlHintsLine().IsEmpty());

	// Live rebind: both strings have to follow without rebuilding the widget.
	TestTrue(TEXT("interact rebind accepted"),
		SAOMMOKeybinds::SetKey(TEXT("Interact"), EKeys::F) == SAOMMOKeybinds::ESetKeyResult::Ok);
	TestTrue(TEXT("inventory rebind accepted"),
		SAOMMOKeybinds::SetKey(TEXT("Inventory"), EKeys::G) == SAOMMOKeybinds::ESetKeyResult::Ok);

	Hud->RefreshControlHints();

	const FString NewInteract = SAOMMOKeybinds::GetKey(TEXT("Interact")).GetDisplayName().ToString();
	const FString NewInventory = SAOMMOKeybinds::GetKey(TEXT("Inventory")).GetDisplayName().ToString();
	TestEqual(TEXT("title follows the new keys"),
		Title->GetText().ToString(),
		FString::Printf(TEXT("EQUIPMENT  (%s / %s to close)"), *NewInteract, *NewInventory));
	TestTrue(TEXT("hint line follows the new interact key"), Hud->GetControlHintsLine().Contains(NewInteract));
	TestTrue(TEXT("hint line follows the new inventory key"), Hud->GetControlHintsLine().Contains(NewInventory));

	// The focus prefix is fed from the same member; keep its source honest.
	TestTrue(TEXT("focus key source follows the rebind"),
		SAOMMOKeybinds::GetKey(TEXT("Interact")) == EKeys::F);

	SAOMMOKeybinds::ResetToDefaults();
	return true;
}

#endif // WITH_AUTOMATION_TESTS
