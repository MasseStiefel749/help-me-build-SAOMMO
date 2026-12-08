// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "SAOMMOTestWorld.h"
#include "Enemy.h"
#include "CombatInterfaces.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Engine/DamageEvents.h"

#if WITH_AUTOMATION_TESTS

/**
 *  Attack-cooldown timer lifecycle (Enemy hardening follow-up).
 *
 *  AEnemy::PerformAttack() arms its cooldown with a lambda that captures
 *  `this` raw. The FTimerHandle used to be a *local* variable, so the timer
 *  could never be cancelled and could outlive the actor - a write into freed
 *  memory once the corpse's 2s lifespan had run out (RecoverTime is
 *  EditAnywhere up to 10s, so the timer can legitimately outlast it). The
 *  handle is now a member and Die() / EndPlay() cancel it.
 *
 *  Assertable here:
 *  - the cooldown timer really is armed by an attack;
 *  - Die() cancels it, so no lambda survives the actor on the kill path.
 *
 *  DOCUMENTED TEST GAP: the EndPlay() half is NOT covered by this harness.
 *  AActor::RouteEndPlay() only calls EndPlay() when ActorHasBegunPlay is
 *  set, and BeginPlay never runs in the bare world that
 *  SAOMMOTest::CreateTestWorld() creates - so Destroy() skips EndPlay
 *  entirely here. In a real session BeginPlay runs, so EndPlay runs too.
 *  Reaching it from a test would need a world that begins play.
 *
 *  BeginPlay does not run either, so CurrentHealth is set by hand - the
 *  same convention SAOMMOEnemySpawnerTests and SAOMMOKillRewardTests use.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMOEnemyCooldownTimerLifecycleTest,
	"SAOMMOnew.Enemies.CooldownTimerLifecycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMOEnemyCooldownTimerLifecycleTest::RunTest(const FString& Parameters)
{
	UWorld* World = SAOMMOTest::CreateTestWorld();
	if (!TestNotNull(TEXT("Test world created"), World))
	{
		return false;
	}

	AEnemy* Enemy = World->SpawnActor<AEnemy>(FVector::ZeroVector, FRotator::ZeroRotator);
	ACharacter* Target = World->SpawnActor<ACharacter>(FVector(50.0f, 0.0f, 0.0f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Enemy spawned"), Enemy)
		|| !TestNotNull(TEXT("Target pawn spawned"), Target))
	{
		SAOMMOTest::DestroyTestWorld(World);
		return false;
	}

	FTimerManager& Timers = World->GetTimerManager();
	const FTimerHandle& Cooldown = Enemy->GetAttackCooldownHandle();

	// Nothing armed it yet: the handle is a fresh, unknown timer.
	TestFalse(TEXT("No cooldown timer before an attack"), Timers.IsTimerActive(Cooldown));

	// NotifyDanger() is the public IDamageable entry point that caches the
	// target and moves Idle -> Approach. It avoids GetPlayerPawn(), which
	// returns null in a bare world (no player controller exists there).
	IDamageable* Damageable = Enemy;
	Damageable->NotifyDanger(FVector::ZeroVector, Target);
	TestTrue(TEXT("Enemy switched to Approach"), Enemy->GetState() == EEnemyState::Approach);

	// Tick 1: 50cm to the target is inside AttackRange (120cm) -> Attack.
	// Tick 2: Attack calls PerformAttack(), which arms the cooldown.
	// AEnemy::Tick is protected, so go through the public AActor entry
	// point - the same trick the other tests use for TakeDamage.
	AActor* EnemyAsActor = Enemy;
	EnemyAsActor->Tick(0.1f);
	EnemyAsActor->Tick(0.1f);

	TestTrue(TEXT("Enemy reached Recover after attacking"), Enemy->GetState() == EEnemyState::Recover);
	TestTrue(TEXT("Attack cooldown timer armed by PerformAttack"), Timers.IsTimerActive(Cooldown));

	// Kill it: Die() has to cancel the lambda that captured `this` raw.
	Enemy->CurrentHealth = 1.0f;
	EnemyAsActor->TakeDamage(10000.0f, FDamageEvent(), nullptr, nullptr);

	TestTrue(TEXT("Killing blow drained health"), Enemy->CurrentHealth <= 0.0f);
	TestFalse(TEXT("Cooldown timer cancelled on death"), Timers.IsTimerActive(Cooldown));

	SAOMMOTest::DestroyTestWorld(World);
	return true;
}

#endif // WITH_AUTOMATION_TESTS
