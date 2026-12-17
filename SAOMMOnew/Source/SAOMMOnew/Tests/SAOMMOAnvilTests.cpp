// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "SAOMMOTestWorld.h"
#include "Anvil.h"
#include "InventoryComponent.h"
#include "ItemTypes.h"
#include "PlayerCharacter.h"
#include "PlayerSaveGame.h"
#include "ProgressionComponent.h"
#include "Sword.h"
#include "Kismet/GameplayStatics.h"

#if WITH_AUTOMATION_TESTS

/**
 *  Gear upgrade at the anvil (ADR-015 ADOPT #1, ADR-018).
 *
 *  Pins the three contracts the feature is built on:
 *    1. ingredients are spent only when the full price is payable, and the
 *       upgrade level lands on the progression component,
 *    2. the sword re-derives Damage from its captured base (idempotent, no
 *       double-stacking),
 *    3. the level survives a save roundtrip, and a save written before this
 *       field existed reads back as 0 (old saves keep working).
 *
 *  The E-press itself is NOT covered here: like every other interactable, the
 *  eye trace has no line-trace query in the bare automation world (documented
 *  in SAOMMOInteractTests), so TryUpgrade is called directly.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOAnvilUpgradeTest,
	"SAOMMOnew.Upgrade.AnvilBuysLevelAndSpendsIngredients",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOAnvilUpgradeTest::RunTest(const FString& Parameters)
{
	UWorld* World = SAOMMOTest::CreateTestWorld();
	if (!TestNotNull(TEXT("Test world created"), World))
	{
		return false;
	}

	APlayerCharacter* Character = World->SpawnActor<APlayerCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAnvil* Anvil = World->SpawnActor<AAnvil>(FVector(500.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player character spawned"), Character)
		|| !TestNotNull(TEXT("Anvil spawned"), Anvil))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	UInventoryComponent* Inventory = Character->GetInventory();
	UProgressionComponent* Progression = Character->GetProgression();
	if (!TestNotNull(TEXT("Character owns an inventory"), Inventory)
		|| !TestNotNull(TEXT("Character owns a progression component"), Progression))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	TestEqual(TEXT("Fresh character has no gear upgrades"), Progression->SwordUpgradeLevel, 0);

	FInventoryItem Material;
	Material.ItemId = FName(TEXT("IronScrap"));
	Material.Type = EItemType::Material;
	Material.Count = 3;
	Inventory->AddItem(Material);

	FInventoryItem Herb;
	Herb.ItemId = FName(TEXT("HealthHerb"));
	Herb.Type = EItemType::Consumable;
	Herb.Count = 1;
	Inventory->AddItem(Herb);

	TestTrue(TEXT("Payable upgrade succeeds"), Anvil->TryUpgrade(Character));
	TestEqual(TEXT("Full material price spent"), Inventory->GetItemCount(FName(TEXT("IronScrap"))), 0);
	TestEqual(TEXT("Full herb price spent"), Inventory->GetItemCount(FName(TEXT("HealthHerb"))), 0);
	TestEqual(TEXT("One upgrade level recorded"), Progression->SwordUpgradeLevel, 1);

	// Nothing left to pay with: the second press must neither consume nor
	// grant a free level (checks run before any removal).
	TestFalse(TEXT("Empty pocket upgrade is refused"), Anvil->TryUpgrade(Character));
	TestEqual(TEXT("Refused upgrade did not change the level"), Progression->SwordUpgradeLevel, 1);

	SAOMMOTest::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOAnvilShortIngredientsTest,
	"SAOMMOnew.Upgrade.AnvilRefusesShortIngredients",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOAnvilShortIngredientsTest::RunTest(const FString& Parameters)
{
	UWorld* World = SAOMMOTest::CreateTestWorld();
	if (!TestNotNull(TEXT("Test world created"), World))
	{
		return false;
	}

	APlayerCharacter* Character = World->SpawnActor<APlayerCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	AAnvil* Anvil = World->SpawnActor<AAnvil>(FVector(500.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player character spawned"), Character)
		|| !TestNotNull(TEXT("Anvil spawned"), Anvil))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	UInventoryComponent* Inventory = Character->GetInventory();
	UProgressionComponent* Progression = Character->GetProgression();
	if (!TestNotNull(TEXT("Character owns an inventory"), Inventory)
		|| !TestNotNull(TEXT("Character owns a progression component"), Progression))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	// One material short of the price of 3, herbs missing entirely.
	FInventoryItem Material;
	Material.ItemId = FName(TEXT("IronScrap"));
	Material.Type = EItemType::Material;
	Material.Count = 2;
	Inventory->AddItem(Material);

	TestFalse(TEXT("Short on material is refused"), Anvil->TryUpgrade(Character));
	TestEqual(TEXT("Nothing was consumed"), Inventory->GetItemCount(FName(TEXT("IronScrap"))), 2);
	TestEqual(TEXT("No level was granted"), Progression->SwordUpgradeLevel, 0);

	// Materials complete, secondary ingredient still missing.
	Material.Count = 1;
	Inventory->AddItem(Material);
	TestFalse(TEXT("Missing herb is refused"), Anvil->TryUpgrade(Character));
	TestEqual(TEXT("Materials untouched by the failed attempt"),
		Inventory->GetItemCount(FName(TEXT("IronScrap"))), 3);
	TestEqual(TEXT("Still no level"), Progression->SwordUpgradeLevel, 0);

	SAOMMOTest::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOSwordUpgradeDerivationTest,
	"SAOMMOnew.Upgrade.SwordDamageDerivesFromUpgradeLevel",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOSwordUpgradeDerivationTest::RunTest(const FString& Parameters)
{
	UWorld* World = SAOMMOTest::CreateTestWorld();
	if (!TestNotNull(TEXT("Test world created"), World))
	{
		return false;
	}

	ASword* Sword = World->SpawnActor<ASword>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Sword spawned"), Sword))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	const float Base = Sword->Damage;
	TestTrue(TEXT("Native sword default damage is positive"), Base > 0.0f);

	// Level 0 = base, and re-applying the same level must not stack twice.
	Sword->ApplyUpgrade(0);
	TestTrue(TEXT("Level 0 keeps the base damage"), FMath::IsNearlyEqual(Sword->Damage, Base));
	Sword->ApplyUpgrade(2);
	TestTrue(TEXT("Two levels add exactly two damage"), FMath::IsNearlyEqual(Sword->Damage, Base + 2.0f));
	Sword->ApplyUpgrade(2);
	TestTrue(TEXT("Re-applying the same level does not stack"),
		FMath::IsNearlyEqual(Sword->Damage, Base + 2.0f));
	Sword->ApplyUpgrade(1);
	TestTrue(TEXT("Lower level re-derives instead of accumulating"),
		FMath::IsNearlyEqual(Sword->Damage, Base + 1.0f));

	// A designer-tuned sword keeps its own value as the base (capture happens
	// on the first apply, and the value is never overwritten by the level).
	ASword* Tuned = World->SpawnActor<ASword>(FVector(100.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Second sword spawned"), Tuned))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}
	Tuned->Damage = 5.0f;
	Tuned->ApplyUpgrade(2);
	TestTrue(TEXT("Designer base plus level"), FMath::IsNearlyEqual(Tuned->Damage, 7.0f));

	// Negative levels must never heal the weapon below its base.
	Sword->ApplyUpgrade(-5);
	TestTrue(TEXT("Negative level clamps at the base"), FMath::IsNearlyEqual(Sword->Damage, Base));

	SAOMMOTest::DestroyTestWorld(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOSwordUpgradeSaveTest,
	"SAOMMOnew.Upgrade.SwordUpgradeSaveRoundtrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOSwordUpgradeSaveTest::RunTest(const FString& Parameters)
{
	// A save written before this field existed carries no value for it: the
	// C++ default (0) must come back, i.e. old saves need no migration branch.
	UPlayerSaveGame* Fresh = Cast<UPlayerSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPlayerSaveGame::StaticClass()));
	if (!TestNotNull(TEXT("Save object created"), Fresh))
	{
		return false;
	}
	TestEqual(TEXT("Save without the field reads back as no upgrade"), Fresh->SwordUpgradeLevel, 0);

	// The level itself survives the serialize/deserialize roundtrip that
	// SaveProgress/LoadProgress perform (same SaveGameToMemory mechanism the
	// existing save tests pin).
	Fresh->Level = 4;
	Fresh->Experience = 123.0f;
	Fresh->SwordUpgradeLevel = 2;

	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Save serialized to memory"), UGameplayStatics::SaveGameToMemory(Fresh, Bytes)))
	{
		return false;
	}
	UPlayerSaveGame* Loaded = Cast<UPlayerSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Save deserialized"), Loaded))
	{
		return false;
	}
	TestEqual(TEXT("Gear upgrade level survived the roundtrip"), Loaded->SwordUpgradeLevel, 2);
	TestEqual(TEXT("Level survived alongside it"), Loaded->Level, 4);
	TestEqual(TEXT("Experience survived alongside it"), Loaded->Experience, 123.0f);

	return true;
}

#endif // WITH_AUTOMATION_TESTS
