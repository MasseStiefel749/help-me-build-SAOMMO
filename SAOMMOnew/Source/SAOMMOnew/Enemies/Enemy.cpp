// Copyright Epic Games, Inc. All Rights Reserved.

#include "Enemy.h"
#include "EnemyHealthWidget.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/DamageEvents.h"
#include "ProgressionComponent.h"
#include "InventoryComponent.h"
#include "ItemTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

AEnemy::AEnemy()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(35.0f, 90.0f);

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = ApproachSpeed;
		// Smooth turning toward movement input (replaces the old instant
		// snap in MoveTowardTarget).
		GetCharacterMovement()->bOrientRotationToMovement = true;
		// REQUIRED: CharacterMovement skips simulation for controller-less
		// pawns unless this is set — without it AddMovementInput does
		// nothing and enemies stand frozen.
		GetCharacterMovement()->bRunPhysicsWithNoController = true;
	}

	// Visible body: Quinn mesh so enemies read differently from the player.
	// Guarded: a missing asset simply leaves the collision capsule (status
	// quo), it can never break the spawn.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"));
	if (BodyMesh.Succeeded() && GetMesh())
	{
		GetMesh()->SetSkeletalMesh(BodyMesh.Object);
		GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
		GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	}

	// Same skeleton family as the player rig, so the Unarmed anim applies.
	static ConstructorHelpers::FClassFinder<UAnimInstance> BodyAnim(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	if (BodyAnim.Succeeded() && GetMesh())
	{
		GetMesh()->SetAnimInstanceClass(BodyAnim.Class);
	}

	// Front-fall death (same skeleton family). Guarded; without it the
	// corpse simply stands through its lifespan.
	static ConstructorHelpers::FObjectFinder<UAnimSequence> DeathObj(
		TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01"));
	if (DeathObj.Succeeded())
	{
		DeathAnim = DeathObj.Object;
	}

	// Floating health bar above the head (screen space, code-only widget).
	HealthBarComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBar"));
	HealthBarComp->SetupAttachment(GetRootComponent());
	HealthBarComp->SetWidgetClass(UEnemyHealthWidget::StaticClass());
	HealthBarComp->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBarComp->SetDrawSize(FVector2D(140.0f, 14.0f));
	HealthBarComp->SetRelativeLocation(FVector(0.0f, 0.0f, 200.0f));
}

void AEnemy::BeginPlay()
{
	Super::BeginPlay();

	CurrentHealth = MaxHealth;
	State = EEnemyState::Idle;
	HomeLocation = GetActorLocation();
	UpdateHealthBar();

	// Apply the (possibly Editor-tuned) approach speed; the constructor only
	// sees the C++ default.
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = ApproachSpeed;
	}
}

void AEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Corpses keep ticking (mesh anim + lifespan) but the FSM is done.
	if (bDead)
	{
		return;
	}

	UpdateState(DeltaTime);
}

void AEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Cancel the attack-cooldown lambda explicitly. ClearAllTimersForObject()
	// would NOT do this: a lambda timer binds to no object, so the manager
	// cannot associate it with this actor - only the stored handle can.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackCooldownHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AEnemy::UpdateState(float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Acquire / validate the target once per tick.
	if (!TargetPawn.IsValid())
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			TargetPawn = Player;
		}
	}

	switch (State)
	{
	case EEnemyState::Idle:
		if (TargetPawn.IsValid())
		{
			const float Dist = FVector::Dist(GetActorLocation(), TargetPawn->GetActorLocation());
			if (Dist <= DetectRange)
			{
				State = EEnemyState::Approach;
			}
		}
		else if (FVector::Dist(GetActorLocation(), HomeLocation) > 600.0f)
		{
			// Leashed out and lost the trail: walk home, then rest.
			MoveTowardLocation(HomeLocation);
		}
		break;

	case EEnemyState::Approach:
		if (!TargetPawn.IsValid())
		{
			State = EEnemyState::Idle;
			break;
		}
		{
			const float Dist = FVector::Dist(GetActorLocation(), TargetPawn->GetActorLocation());
			if (Dist <= AttackRange)
			{
				State = EEnemyState::Attack;
			}
			else if (Dist > DetectRange * 2.0f)
			{
				// Leash: outran the encounter, drop back to idle.
				TargetPawn = nullptr;
				State = EEnemyState::Idle;
			}
			else
			{
				MoveTowardLocation(TargetPawn->GetActorLocation());
			}
		}
		break;

	case EEnemyState::Attack:
		if (!TargetPawn.IsValid())
		{
			State = EEnemyState::Idle;
			break;
		}
		PerformAttack();
		RecoverRemaining = RecoverTime;
		State = EEnemyState::Recover;
		break;

	case EEnemyState::Recover:
		RecoverRemaining -= DeltaTime;
		if (RecoverRemaining <= 0.0f)
		{
			State = EEnemyState::Approach;
		}
		break;

	default:
		break;
	}
}

void AEnemy::MoveTowardLocation(const FVector& Destination)
{
	// Steer through CharacterMovement (no NavMesh needed for direct input
	// steering). This gives real velocity, so the locomotion anim blends,
	// collision slides, and turning smooths via bOrientRotationToMovement.
	// (Was: SetActorLocation teleport, which left velocity at zero = the
	// anim graph always saw idle, plus instant rotation snaps.)
	// bRunPhysicsWithNoController (ctor) is what lets this work without an
	// AI controller at all.
	const FVector Direction = (Destination - GetActorLocation()).GetSafeNormal();
	AddMovementInput(Direction, 1.0f);
}

void AEnemy::PerformAttack()
{
	if (!TargetPawn.IsValid() || !bAttackReady)
	{
		return;
	}

	const float Dist = FVector::Dist(GetActorLocation(), TargetPawn->GetActorLocation());
	if (Dist <= AttackRange)
	{
		TargetPawn->TakeDamage(AttackDamage, FDamageEvent(), GetController(), this);
		// Knockback: the victim gets shoved away from this enemy's attack.
		PushAway(TargetPawn.Get(), GetActorLocation(), AttackKnockbackSpeed);
		bAttackReady = false;
		// Cooldown tied to the recover period (was SetTimerForNextTick = no cooldown).
		// The handle is a member, not a discarded local: only then can Die()
		// and EndPlay() cancel the lambda, which captures `this` raw.
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(AttackCooldownHandle, [this]()
			{
				bAttackReady = true;
			}, FMath::Max(0.1f, RecoverTime), false);
		}
		else
		{
			bAttackReady = true;
		}
	}
}

float AEnemy::TakeDamage(float Damage, const struct FDamageEvent& DamageEvent,
	class AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || CurrentHealth <= 0.0f || Damage <= 0.0f)
	{
		return 0.0f;
	}

	if (EventInstigator)
	{
		Killer = EventInstigator;
	}
	else if (DamageCauser)
	{
		// Melee path passes the sword as causer with a null controller;
		// credit its instigator so XP/loot still route to the killer.
		Killer = DamageCauser->GetInstigatorController();
	}

	CurrentHealth = FMath::Max(0.0f, CurrentHealth - Damage);

	if (CurrentHealth <= 0.0f)
	{
		// Directional nudge for the ragdoll: away from whatever dealt the
		// final blow (no impulse parameter on the TakeDamage path).
		if (DamageCauser)
		{
			const FVector Away = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
			PendingRagdollImpulse = Away * FMath::Clamp(Damage * 150.0f, 100.0f, 900.0f);
		}
		Die();
	}
	else
	{
		UpdateHealthBar();
		// Knockback while alive: the hit shoves the body away from the
		// attacker (the ragdoll handles the dying case instead).
		PushAway(this, DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation(), HitKnockbackSpeed);
	}

	return Damage;
}

void AEnemy::PushAway(AActor* Target, const FVector& Origin, float Speed)
{
	ACharacter* Character = Cast<ACharacter>(Target);
	if (!Character || Speed <= 0.0f)
	{
		return;
	}
	FVector Away = Character->GetActorLocation() - Origin;
	Away.Z = 0.0f;
	if (Away.IsNearlyZero())
	{
		return; // origin sits exactly under the target - no sensible direction
	}
	// Pure horizontal launch: XY set to the push, existing vertical motion kept.
	Character->LaunchCharacter(Away.GetSafeNormal() * Speed, /*bXYOverride=*/true, /*bZOverride=*/false);
}

void AEnemy::Die()
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	State = EEnemyState::Idle;

	// Cancel the attack-cooldown lambda now: the corpse lives on for its
	// lifespan, and nothing may write into this actor once it is destroyed.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackCooldownHandle);
	}

	// Corpse handling: the capsule stops blocking (the player may walk
	// through the body); Tick() skips the FSM once bDead. Lifespan below
	// destroys the actor once the body has settled.
	if (GetCapsuleComponent())
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// Ragdoll-lite: the body falls under physics so the killing blow reads
	// physical instead of playing a canned fall in place. Falls back to the
	// death animation when the mesh has no physics asset to simulate.
	if (USkeletalMeshComponent* Body = GetMesh())
	{
		if (Body->GetPhysicsAsset())
		{
			Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Body->SetCollisionObjectType(ECC_PhysicsBody);
			Body->SetAllBodiesSimulatePhysics(true);
			Body->SetSimulatePhysics(true); // also wakes the bodies
			if (!PendingRagdollImpulse.IsNearlyZero())
			{
				// Velocity change (mass-independent): a small, predictable nudge.
				Body->AddImpulse(PendingRagdollImpulse, NAME_None, /*bVelChange=*/true);
			}
		}
		else if (DeathAnim)
		{
			Body->PlayAnimation(DeathAnim, false);
		}
	}
	if (HealthBarComp)
	{
		HealthBarComp->SetVisibility(false);
	}

	// Fight->Loot->Improve: grant XP + loot to the killer's components.
	if (APawn* KillerPawn = Killer.IsValid() ? Killer->GetPawn() : nullptr)
	{
		if (UProgressionComponent* Prog = KillerPawn->FindComponentByClass<UProgressionComponent>())
		{
			Prog->AddExperience(XPReward);
		}
		if (!LootItemId.IsNone() && LootCount > 0)
		{
			if (UInventoryComponent* Inv = KillerPawn->FindComponentByClass<UInventoryComponent>())
			{
				FInventoryItem Loot;
				Loot.ItemId = LootItemId;
				Loot.Count = LootCount;
				Inv->AddItem(Loot);
			}
		}
	}

	OnDied.Broadcast();

	if (GetWorld())
	{
		SetLifeSpan(2.0f);
	}
	else
	{
		Destroy();
	}
}

void AEnemy::ApplyDamage(float Damage, AActor* DamageCauser, const FVector& DamageLocation, const FVector& DamageImpulse)
{
	if (bDead || CurrentHealth <= 0.0f || Damage <= 0.0f)
	{
		return;
	}

	if (DamageCauser)
	{
		Killer = DamageCauser->GetInstigatorController();
	}

	CurrentHealth = FMath::Max(0.0f, CurrentHealth - Damage);

	if (DamageImpulse.SizeSquared() > KINDA_SMALL_NUMBER && GetCharacterMovement())
	{
		GetCharacterMovement()->AddImpulse(DamageImpulse, true);
	}

	if (CurrentHealth <= 0.0f)
	{
		// Ragdoll push: prefer the real damage impulse; the melee path passes
		// zero, so push away from the hit location instead.
		PendingRagdollImpulse = DamageImpulse.SizeSquared() > KINDA_SMALL_NUMBER
			? DamageImpulse
			: (GetActorLocation() - DamageLocation).GetSafeNormal()
				* FMath::Clamp(Damage * 150.0f, 100.0f, 900.0f);
		Die();
	}
	else
	{
		UpdateHealthBar();
		// Knockback while alive: away from the damage causer, else away from
		// the hit point (the melee path passes the sword as causer).
		PushAway(this,
			DamageCauser ? DamageCauser->GetActorLocation() : DamageLocation,
			HitKnockbackSpeed);
	}
}

void AEnemy::UpdateHealthBar()
{
	if (!HealthBarComp)
	{
		return;
	}
	if (UEnemyHealthWidget* Bar = Cast<UEnemyHealthWidget>(HealthBarComp->GetUserWidgetObject()))
	{
		Bar->SetFraction(MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0.0f);
	}
}

void AEnemy::HandleDeath()
{
	Die();
}

void AEnemy::ApplyHealing(float Healing, AActor* Healer)
{
	// S06-P05 Damagevalidierung: negative Heilung ist kein verkappter Schadenweg,
	// Tote werden nicht geheilt (gleiche Guard-Semantik wie TakeDamage).
	if (bDead || CurrentHealth <= 0.0f || Healing <= 0.0f)
	{
		return;
	}
	CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + Healing);
}

void AEnemy::NotifyDanger(const FVector& DangerLocation, AActor* DangerSource)
{
	// First prototype: simply become aware of the player when danger is nearby.
	if (APawn* Player = Cast<APawn>(DangerSource))
	{
		TargetPawn = Player;
		if (State == EEnemyState::Idle)
		{
			State = EEnemyState::Approach;
		}
	}
}
