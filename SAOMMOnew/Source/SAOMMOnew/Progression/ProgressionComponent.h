// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ProgressionComponent.generated.h"

/** Broadcast when the character levels up. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);

/**
 *  Progression component (Band 3 §12).
 *
 *  Long-term progression (XP, levels, skills, equipment) must not be implemented
 *  before the core combat loop works. This minimal component exists so the loop
 *  has a place to record XP; it deliberately does no balancing.
 */
UCLASS(ClassGroup = (Game), meta = (BlueprintSpawnableComponent))
class UProgressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UProgressionComponent();

	/** Current level (1-based). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Progression")
	int32 Level = 1;

	/** Current experience toward the next level. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Progression")
	float Experience = 0.0f;

	/**
	 *  Gear upgrades bought at the anvil (ADR-015 ADOPT #1, ADR-018).
	 *
	 *  Each level adds +1 to sword damage; the sword re-derives its live
	 *  Damage from this value (ASword::ApplyUpgrade), so a respawn or a
	 *  reload cannot lose or double-count an upgrade. Saved with the rest of
	 *  the progression (UPlayerSaveGame::SwordUpgradeLevel).
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Progression")
	int32 SwordUpgradeLevel = 0;

	/** Experience required to advance one level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Progression", meta = (ClampMin = 1))
	float ExperiencePerLevel = 100.0f;

	/** Broadcast when Level increases. */
	UPROPERTY(BlueprintAssignable, Category = "Progression")
	FOnLevelUp OnLevelUp;

	/** Adds experience and resolves any level-ups. Returns the new level. */
	UFUNCTION(BlueprintCallable, Category = "Progression")
	int32 AddExperience(float Amount);

	/** Overwrites level/XP (save/load). Broadcasts only on level change. */
	UFUNCTION(BlueprintCallable, Category = "Progression")
	void SetProgress(int32 NewLevel, float NewExperience);

protected:

	void CheckLevelUp();
};
