// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sword.generated.h"

class UStaticMeshComponent;
class USphereComponent;

/** Broadcast when the sword strikes an actor. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSwordHit, AActor*, HitActor, float, Damage);

/**
 *  Weapon actor (Band 2 §8).
 *
 *  Responsibilities kept on the weapon rather than the character:
 *  - visual mesh
 *  - collision / hit detection
 *  - damage information
 *  - owner information
 *  - movement tracking (swing velocity, Band 3 §8)
 *
 *  First prototype uses an overlap volume for hit detection (Band 2 §9).
 */
UCLASS(Blueprintable)
class ASword : public AActor
{
	GENERATED_BODY()

	/** Root and collision volume for hit detection. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	USphereComponent* BladeCollision;

	/** Optional visual mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* Mesh;

	/** Cross-guard visual (blockout). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* GuardMesh;

	/** Grip visual (blockout). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* HandleMesh;

	/** Pommel gem visual (real sword only). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* GemMesh;

	/** Blade tip visual (real sword only). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* TipMesh;

public:

	ASword();

	/** Damage dealt on a successful hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = 0, ClampMax = 1000))
	float Damage = 1.0f;

	/**
	 *  Base damage before gear upgrades (ADR-018). Captured from Damage on the
	 *  first ApplyUpgrade call, so a designer-tuned value stays the base and
	 *  repeated applies re-derive the same result instead of stacking twice.
	 *  -1 = not captured yet.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	float BaseDamage = -1.0f;

	/**
	 *  Re-derives Damage as BaseDamage + UpgradeLevels (ADR-015 gear upgrade).
	 *  Idempotent: calling it with the same level twice changes nothing, and a
	 *  level of 0 restores the base value. Clamped to the Damage range above.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ApplyUpgrade(int32 UpgradeLevels);

	/** When false, overlaps do not deal damage. The combat component arms this only during a real swing (Band 3 §7). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	bool bHitEnabled = true;

	/** Arms or disarms hit detection without destroying the weapon. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void SetHitEnabled(bool bEnabled) { bHitEnabled = bEnabled; }

	/** Detaches the weapon from its wielder and hands it to physics, so the
	 *  blade falls to the ground instead of vanishing with a dead body.
	 *  Inherits the last swing velocity as initial motion. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void DropPhysics();

	/** Toggles shadow casting on all blade parts (off in first person: a
	 *  floating sword shadow with no visible wielder reads as a bug). */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void SetShadowCasting(bool bEnabled);

	/** Blade mesh (tip toward mesh-local -Y by author layout). */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	UStaticMeshComponent* GetBladeMesh() const { return Mesh; }

	/** Minimum time between two hits against the same actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = 0, ClampMax = 5, Units = "s"))
	float PerTargetCooldown = 0.4f;

	/** Broadcast when the sword strikes an actor. */
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FOnSwordHit OnSwordHit;

	/** Returns the current swing velocity in cm/s (Band 3 §8). */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	FVector GetSwingVelocity() const { return SwingVelocity; }

	/** Sets the actor that owns this weapon (typically the wielder). */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void SetOwnerActor(AActor* NewOwner)
	{
		OwnerActor = NewOwner;
		// Mirror into AActor ownership so GetInstigatorController() on the
		// sword resolves to the wielder (kill credit, damage causer chain).
		SetOwner(NewOwner);
	}

	/** Returns the wielding actor; hits against it are ignored. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	AActor* GetOwnerActor() const { return OwnerActor.Get(); }

protected:

	/** Actor that wields this weapon; hits against it are ignored. */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TWeakObjectPtr<AActor> OwnerActor;

	/** Last frame world position, used to estimate swing velocity. */
	FVector PreviousLocation = FVector::ZeroVector;

	/** Estimated swing velocity in cm/s. */
	FVector SwingVelocity = FVector::ZeroVector;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
};
