// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "ItemTypes.h"
#include "PlayerSaveGame.generated.h"

/**
 *  Built-in save wrapper (Band 2 §15).
 *
 *  Uses Unreal's USaveGame rather than a custom framework, per the architecture
 *  decision to keep the first save implementation simple. A custom save system
 *  is only introduced if USaveGame proves insufficient.
 */
UCLASS()
class UPlayerSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	/** Save slot identifier. */
	UPROPERTY(VisibleAnywhere, Category = "Save")
	FString SlotName = TEXT("PlayerSave");

	/** User index for multiple local players. */
	UPROPERTY(VisibleAnywhere, Category = "Save")
	int32 UserIndex = 0;

	/** Last saved player location. */
	UPROPERTY(EditAnywhere, Category = "Save")
	FVector PlayerLocation = FVector::ZeroVector;

	/** Last saved player rotation. */
	UPROPERTY(EditAnywhere, Category = "Save")
	FRotator PlayerRotation = FRotator::ZeroRotator;

	/** Persisted player health. */
	UPROPERTY(EditAnywhere, Category = "Save")
	float PlayerHealth = 0.0f;

	/** Persisted inventory. */
	UPROPERTY(EditAnywhere, Category = "Save")
	TArray<FInventoryItem> Inventory;

	/** Persisted progression. */
	UPROPERTY(EditAnywhere, Category = "Save")
	int32 Level = 1;

	UPROPERTY(EditAnywhere, Category = "Save")
	float Experience = 0.0f;

	/**
	 *  Anvil gear upgrades bought so far (ADR-015 #1, ADR-018). 0 = base
	 *  damage. Saves written before this field existed deserialize to the C++
	 *  default (0), i.e. old saves keep working with no migration branch.
	 */
	UPROPERTY(EditAnywhere, Category = "Save")
	int32 SwordUpgradeLevel = 0;
};
