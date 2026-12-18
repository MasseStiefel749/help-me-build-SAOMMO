// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerHudWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UBorder;

/**
 *  Code-only HUD (Band 3 playable feedback, no Editor widget needed).
 *
 *  Polls the owning pawn every tick: health bar, level/XP line and the
 *  current interaction focus name. Created by AMainPlayerController for
 *  local players; safe with no pawn (shows empty defaults).
 */
UCLASS(Blueprintable)
class UPlayerHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Pushes fresh stats into the bars/texts. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void SetStats(float CurrentHealth, float MaxHealth, int32 Level, float Experience, const FString& FocusName);

	/** Toggles the inventory screen (E with empty hands / I key). */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void ToggleInventory();

	/** True while the inventory screen is shown. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	bool IsInventoryOpen() const { return bInventoryOpen; }

	/**
	 *  Re-reads the rebindable keys (KeybindSettings, ADR-019) into the
	 *  equipment title, the focus prefix and the control-hints line, so the
	 *  HUD never shows a key the player has changed. Called when the tree is
	 *  built, on construct and whenever the inventory opens; public so the
	 *  automation test can drive it after a rebind.
	 */
	void RefreshControlHints();

	/** The control-hints line as last built (keys from KeybindSettings). */
	const FString& GetControlHintsLine() const { return ControlHintsLine; }

protected:

	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Builds the tree before the first TakeWidget (see the .cpp). */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** Creates canvas + widgets once; guarded, safe to call twice. */
	void BuildHudLayout();

	UPROPERTY()
	TObjectPtr<UProgressBar> HealthBar = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> HealthText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> LevelText = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> FocusText = nullptr;

	/** Center-screen aim crosshair. */
	UPROPERTY()
	TObjectPtr<UTextBlock> Crosshair = nullptr;

	/** Inventory screen root (hidden unless open). */
	UPROPERTY()
	TObjectPtr<UVerticalBox> InventoryPanel = nullptr;

	/** Dark backing border toggled together with the panel. */
	UPROPERTY()
	TObjectPtr<UBorder> InvBorder = nullptr;

	/** Equipment title; its "(E / I to close)" hint follows the keybinds. */
	UPROPERTY()
	TObjectPtr<UTextBlock> InvTitle = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> InvBody = nullptr;

	/** Interact key name (e.g. "E"), kept for the per-tick focus prefix. */
	FString InteractKeyName;

	/** Control-hints line built from KeybindSettings by RefreshControlHints. */
	FString ControlHintsLine;

	bool bInventoryOpen = false;

	/** Rebuilds the inventory text from the possessed pawn. */
	void RefreshInventory();
};
