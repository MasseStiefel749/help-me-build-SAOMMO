// Copyright Epic Games, Inc. All Rights Reserved.

#include "Anvil.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "InventoryComponent.h"
#include "ItemTypes.h"
#include "PlayerCharacter.h"
#include "ProgressionComponent.h"
#include "Sword.h"

namespace
{
	/** Playtest feedback, same channel ItemPickup/InteractionComponent use. */
	void AnvilMessage(const FString& Text, const FColor& Color)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.5f, Color, Text);
		}
	}
}

AAnvil::AAnvil()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;

	// The eye trace (UInteractionComponent, ECC_Visibility) only resolves
	// BLOCKING actors - same requirement AItemPickup documents for its volume.
	// BlockAll keeps the anvil a physical object the player walks around.
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
}

bool AAnvil::TryUpgrade(AActor* Caller)
{
	if (!Caller)
	{
		AnvilMessage(TEXT("Anvil: no caller"), FColor::Yellow);
		return false;
	}

	UInventoryComponent* Inventory = Caller->FindComponentByClass<UInventoryComponent>();
	UProgressionComponent* Progression = Caller->FindComponentByClass<UProgressionComponent>();
	if (!Inventory || !Progression)
	{
		AnvilMessage(TEXT("Anvil: caller has no inventory/progression"), FColor::Yellow);
		return false;
	}

	// 1) Check everything BEFORE spending (no material loss on a failed upgrade).
	const int32 HaveMaterial = Inventory->GetItemCount(MaterialItemId);
	const int32 HaveSecondary = Inventory->GetItemCount(SecondaryItemId);
	const bool bMaterialOk = HaveMaterial >= MaterialCost;
	const bool bSecondaryOk = HaveSecondary >= SecondaryCost;
	if (!bMaterialOk || !bSecondaryOk)
	{
		AnvilMessage(FString::Printf(
			TEXT("Anvil: need %d x %s (have %d) and %d x %s (have %d)"),
			MaterialCost, *MaterialItemId.ToString(), HaveMaterial,
			SecondaryCost, *SecondaryItemId.ToString(), HaveSecondary),
			FColor::Yellow);
		return false;
	}

	// 2) Spend, then apply. RemoveItem returns what it actually removed; a
	//    short removal would mean the counts drifted, so treat it as failure
	//    and stop before touching the upgrade level.
	const int32 RemovedMaterial = Inventory->RemoveItem(MaterialItemId, MaterialCost);
	const int32 RemovedSecondary = SecondaryCost > 0
		? Inventory->RemoveItem(SecondaryItemId, SecondaryCost)
		: SecondaryCost;
	if (RemovedMaterial < MaterialCost || RemovedSecondary < SecondaryCost)
	{
		// Unreachable after the check above (nothing else mutates the inventory
		// in this call), but if it ever happens: hand everything back and refuse
		// the level rather than granting an upgrade that was not paid for.
		if (RemovedMaterial > 0)
		{
			FInventoryItem Rollback;
			Rollback.ItemId = MaterialItemId;
			Rollback.Count = RemovedMaterial;
			Rollback.Type = EItemType::Material;
			Inventory->AddItem(Rollback);
		}
		if (RemovedSecondary > 0)
		{
			FInventoryItem Rollback;
			Rollback.ItemId = SecondaryItemId;
			Rollback.Count = RemovedSecondary;
			Rollback.Type = EItemType::Consumable;
			Inventory->AddItem(Rollback);
		}
		AnvilMessage(TEXT("Anvil: could not spend ingredients - no upgrade"), FColor::Yellow);
		return false;
	}

	// 3) The level is the persistent fact (Progression -> save). The sword
	//    derives Damage from it, see ADR-018.
	Progression->SwordUpgradeLevel += 1;

	float DamageBefore = -1.0f;
	float DamageAfter = -1.0f;
	if (APlayerCharacter* Player = Cast<APlayerCharacter>(Caller))
	{
		if (ASword* Sword = Player->GetEquippedSword())
		{
			DamageBefore = Sword->Damage;
		}
		Player->ApplySwordUpgrade();
		if (ASword* Sword = Player->GetEquippedSword())
		{
			DamageAfter = Sword->Damage;
		}
	}

	const FString Spent = FString::Printf(TEXT("upgrade %d bought (-%d x %s, -%d x %s)"),
		Progression->SwordUpgradeLevel,
		RemovedMaterial, *MaterialItemId.ToString(),
		RemovedSecondary, *SecondaryItemId.ToString());
	if (DamageBefore >= 0.0f && DamageAfter >= 0.0f)
	{
		AnvilMessage(FString::Printf(TEXT("Anvil: %s  DMG %.0f -> %.0f"),
			*Spent, DamageBefore, DamageAfter), FColor::Green);
	}
	else
	{
		// No live sword (bare test world / not yet spawned): the level is
		// recorded, Damage is derived on the next sword spawn.
		AnvilMessage(FString::Printf(TEXT("Anvil: %s"), *Spent), FColor::Green);
	}
	return true;
}
