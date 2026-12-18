// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "MainMenuWidget.generated.h"

class UButton;
class UComboBoxString;
class UTextBlock;
class UVerticalBox;

/** Lightweight startup menu. Gameplay levels are opened only after Play. */
UCLASS()
class UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& AllGeometry, float DeltaTime) override;

	/** The menu tree is built dynamically, so it must exist before the first
	 *  TakeWidget - see the .cpp for why this cannot happen in NativeConstruct. */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;

	/** Key capture for the STEUERUNG rows (ADR-019): while a row is armed
	 *  every key/mouse-button press is consumed here and never reaches the
	 *  game or the controller's hardcoded shortcuts. */
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void BuildLayout();
	void PopulateVideoOptions();
	void ApplyVideoOptions();

	/** Arms a row for the next key press (shows TASTE DRUECKEN ...). */
	void BeginCapture(FName BindingId);

	/** Leaves the capture state and refreshes every key label. */
	void EndCapture();

	/** Validates + stores Key for the armed row, then applies it to the live input. */
	void CommitCapture(FKey Key);

	/** Rewrites all key button labels from KeybindSettings (armed row shows the prompt). */
	void RefreshKeybindLabels();

	/** Current key of BindingId as shown on the button. */
	FString KeyButtonText(FName BindingId) const;

	/** Registry label of BindingId (fallback: the id itself). */
	FString BindingLabel(FName BindingId) const;

	UFUNCTION()
	void OnApplyClicked();

	UFUNCTION()
	void OnPlayClicked();

	UFUNCTION()
	void OnQuitClicked();

	/** Keybind row handlers (one per row: the button delegate carries no sender). */
	UFUNCTION()
	void OnKeySprintClicked();

	UFUNCTION()
	void OnKeyJumpClicked();

	UFUNCTION()
	void OnKeyAttackClicked();

	UFUNCTION()
	void OnKeyInteractClicked();

	UFUNCTION()
	void OnKeyInventoryClicked();

	UFUNCTION()
	void OnKeyCameraClicked();

	UFUNCTION()
	void OnResetKeybindsClicked();

	UPROPERTY()
	TObjectPtr<UComboBoxString> ResolutionCombo = nullptr;

	UPROPERTY()
	TObjectPtr<UComboBoxString> WindowModeCombo = nullptr;

	UPROPERTY()
	TObjectPtr<UComboBoxString> QualityCombo = nullptr;

	UPROPERTY()
	TObjectPtr<UComboBoxString> RenderScaleCombo = nullptr;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText = nullptr;

	UPROPERTY()
	TObjectPtr<UButton> PlayButton = nullptr;

	/** Key buttons per binding id, for label refreshes after a change. */
	UPROPERTY()
	TMap<FName, TObjectPtr<UButton>> KeyButtons;

	/** Vertical content stack inside the card (measured once in NativeTick). */
	UPROPERTY()
	TObjectPtr<UVerticalBox> LayoutBox = nullptr;

	/** Binding id waiting for the next key press (NAME_None = idle). */
	FName CaptureBinding = NAME_None;

	bool bIsStartingGame = false;

	/** One-shot size report: proves the card still fits a 1280x720 window. */
	bool bLoggedLayoutSize = false;

	/** Ticks waited for the first real layout size (diagnostic). */
	int32 LayoutTickCounter = 0;
};
