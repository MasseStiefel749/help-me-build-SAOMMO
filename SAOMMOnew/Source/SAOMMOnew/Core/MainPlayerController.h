// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "MainPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;
class APlayerCharacter;
class AVRCharacter;
class UPlayerHudWidget;
class UDeathScreenWidget;
class USAOCharacterCreatorWidget;
class UMainMenuWidget;
class UPauseWidget;
/**
 *  SAOMMO player controller (target architecture).
 *
 *  Adds Enhanced Input mapping contexts and respawns the player character when
 *  it is destroyed (Band 3 §11). Kept deliberately smaller than the template
 *  controller; mobile touch controls are deferred.
 */
UCLASS()
class AMainPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:

	/** Input mapping contexts applied on possession. */
	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> MoveAction = nullptr;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> LookAction = nullptr;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> JumpAction = nullptr;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> AttackAction = nullptr;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> ToggleCameraAction = nullptr;

	/** Fallback input actions (FObjectFinder defaults; Blueprint may override). */
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> InteractAction = nullptr;

	/** Transient fallback mapping, built when no contexts are assigned. */
	UPROPERTY()
	TObjectPtr<UInputMappingContext> FallbackMapping = nullptr;

	/** Character class to respawn when the possessed pawn is destroyed. */
	UPROPERTY(EditAnywhere, Category = "Respawn")
	TSubclassOf<APlayerCharacter> CharacterClass;

	/** VR class to respawn while an XR session is active (ADR-017c); the
	 *  controller picks between this and CharacterClass via the shared gate. */
	UPROPERTY(EditAnywhere, Category = "Respawn")
	TSubclassOf<AVRCharacter> VRCharacterClass;

	/** HUD widget class spawned for local players (defaults to the code HUD). */
	UPROPERTY(EditAnywhere, Category = "HUD")
	TSubclassOf<UPlayerHudWidget> HudWidgetClass;

	/** Live HUD instance (local players only). */
	UPROPERTY()
	TObjectPtr<UPlayerHudWidget> HudWidget = nullptr;

	/** Transform used for respawns; can be updated to create checkpoints. */
	FTransform RespawnTransform;

	/** Fallback auto-respawn when the player never presses a key on the death screen. */
	UPROPERTY(EditAnywhere, Category = "Respawn", meta = (ClampMin = 0, ClampMax = 60, Units = "s"))
	float RespawnDelay = 15.0f;

	/** Timer driving the fallback auto-respawn. */
	FTimerHandle RespawnTimer;

	/** True between death and the respawn the player triggers with any key. */
	bool bPendingRespawn = false;

	/** Death overlay shown between death and respawn (local players only). */
	UPROPERTY()
	TObjectPtr<UDeathScreenWidget> DeathScreen = nullptr;

	/** Shows/refreshes the death overlay (call before arming the respawn timer). */
	void BeginDeathScreen();

	/** Character creator overlay (opened with C). */
	UPROPERTY()
	TObjectPtr<USAOCharacterCreatorWidget> CreatorWidget = nullptr;

	/** Main menu shown on the lightweight startup map. */
	UPROPERTY()
	TObjectPtr<UMainMenuWidget> MainMenuWidget = nullptr;

	/** Pause overlay (Esc). Created on demand, hidden when unpaused. */
	UPROPERTY()
	TObjectPtr<UPauseWidget> PauseWidget = nullptr;

	/** Opens the creator overlay for local players (loads CharacterSave if present). */
	void ShowCharacterCreator();

	/** Any key press on the death screen ends the wait and respawns. */
	virtual bool InputKey(const struct FInputKeyEventArgs& Params) override;

	/** Spawns and possesses the respawn pawn (end point of the death delay). */
	void DoRespawn();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;

public:

	AMainPlayerController();

	/** Updates the respawn transform (e.g. from a checkpoint). */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	void SetRespawnTransform(const FTransform& NewRespawn);

	/** Returns the current respawn transform. */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	FTransform GetRespawnTransform() const { return RespawnTransform; }

	/** Saves pawn transform, health, inventory and progression to the slot. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SaveProgress();

	/** Loads the slot into the current pawn (teleport + state). False if no save. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool LoadProgress();

	/** Toggles the inventory screen (safe with no HUD yet). */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ToggleInventory();

	/** True while the inventory screen is open (false with no HUD yet). */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	bool IsInventoryOpen() const;

	/** Toggles pause + overlay (safe with no viewport yet). */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void TogglePauseMenu();

	/** True while the pause overlay is shown. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	bool IsPauseMenuOpen() const;

	/**
	 *  Re-applies the persisted keybinds (KeybindSettings) to the code-built
	 *  mapping contexts and requests one Enhanced Input rebuild (ADR-019).
	 *  Called by the settings menu after a change; safe to call any time.
	 */
	void RefreshKeybinds();

	/** Save slot name (shared with UPlayerSaveGame default). */
	UPROPERTY(EditAnywhere, Category = "Save")
	FString SaveSlotName = TEXT("PlayerSave");

protected:

	/** Creates the code HUD for local players (idempotent, logged). */
	void EnsureHud();

	/** Builds the transient fallback mapping (WASD/mouse/Space/LMB/V/E). */
	void BuildFallbackMapping();

	UFUNCTION()
	void OnPawnDestroyed(AActor* DestroyedActor);
};
