// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Anvil.generated.h"

class UStaticMeshComponent;

/**
 *  Klingenhof anvil (ADR-015 ADOPT #1, gear upgrade).
 *
 *  First real sink for EItemType::Material: an E-interact (desktop path,
 *  UInteractionComponent eye trace) spends a fixed ingredient stack and buys
 *  one gear-upgrade level, which adds +1 to the wielder's sword damage.
 *
 *  Data ownership (ADR-018): the LEVEL lives on UProgressionComponent (the
 *  save/load path), the sword only re-derives its live Damage value from it
 *  (ASword::ApplyUpgrade). The anvil never stores state of its own, so two
 *  anvils, a reload or a respawn cannot disagree with each other.
 *
 *  VR: there is no interaction path on AVRCharacter at all yet, so this is
 *  desktop-E exactly like every other interactable today (documented gap,
 *  not a claim that VR works).
 */
UCLASS(Blueprintable)
class AAnvil : public AActor
{
	GENERATED_BODY()

public:

	AAnvil();

	/** Primary ingredient - the Material-type sink (ADR-015). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Upgrade")
	FName MaterialItemId = TEXT("IronScrap");

	/** How many MaterialItemId one upgrade costs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Upgrade", meta = (ClampMin = 1))
	int32 MaterialCost = 3;

	/** Secondary ingredient (ADR-015: "materials + herbs at a Klingenhof anvil"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Upgrade")
	FName SecondaryItemId = TEXT("HealthHerb");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Upgrade", meta = (ClampMin = 0))
	int32 SecondaryCost = 1;

	/**
	 *  Spends the ingredients and buys one upgrade level on Caller.
	 *  Returns false and spends NOTHING when an ingredient is missing - the
	 *  checks run before any removal, so a failed upgrade cannot eat materials.
	 */
	UFUNCTION(BlueprintCallable, Category = "Upgrade")
	bool TryUpgrade(AActor* Caller);

protected:

	/** Visual + blocking volume (the eye trace only resolves blocking actors). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* Mesh;
};
