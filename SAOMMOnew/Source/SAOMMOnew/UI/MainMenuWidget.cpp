// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainMenuWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "KeybindSettings.h"
#include "MainPlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SWidget.h"

namespace
{
	// Bright sky, warm stone, and leaf green echo the landscape references while
	// keeping the menu readable even when the startup map contains no world art.
	const FLinearColor MenuBackground(0.12f, 0.30f, 0.50f, 1.0f);
	const FLinearColor PanelBackground(0.88f, 0.84f, 0.70f, 1.0f);
	const FLinearColor AccentColor(0.78f, 0.43f, 0.13f, 1.0f);
	const FLinearColor PrimaryButtonColor(0.06f, 0.34f, 0.23f, 1.0f);
	const FLinearColor PrimaryTextColor(0.075f, 0.12f, 0.16f, 1.0f);
	const FLinearColor SecondaryTextColor(0.22f, 0.27f, 0.29f, 1.0f);

	FString ResolutionToString(const FIntPoint& Resolution)
	{
		return FString::Printf(TEXT("%d x %d"), Resolution.X, Resolution.Y);
	}
}

TSharedRef<SWidget> UMainMenuWidget::RebuildWidget()
{
	// The tree must exist before the first TakeWidget: UUserWidget::RebuildWidget
	// reads WidgetTree->RootWidget here and only afterwards fires OnWidgetRebuilt
	// (NativePreConstruct/NativeConstruct). A layout built in NativeConstruct
	// would arrive too late - the viewport would show the empty SSpacer fallback
	// and the menu would never render (found during ADR-019 layout verification).
	// Initialize() is idempotent, and BuildLayout() guards against a second run.
	if (!WidgetTree)
	{
		Initialize();
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	UE_LOG(LogTemp, Display, TEXT("SAOMMO menu: NativeConstruct started; WidgetTree=%s"), WidgetTree ? TEXT("valid") : TEXT("null"));
	SetIsFocusable(true);
	// A stale flag (torn-down menu, aborted session) would swallow the
	// controller's shortcuts in game - never start armed (ADR-019).
	SAOMMOKeybinds::SetCapturing(false);
	CaptureBinding = NAME_None;
	BuildLayout();
	PopulateVideoOptions();
	UE_LOG(LogTemp, Display, TEXT("SAOMMO menu: layout built; root=%s"), WidgetTree && WidgetTree->RootWidget ? *WidgetTree->RootWidget->GetName() : TEXT("none"));
}

void UMainMenuWidget::NativeDestruct()
{
	// Release the global capture flag even when the menu goes away mid-capture.
	SAOMMOKeybinds::SetCapturing(false);
	CaptureBinding = NAME_None;
	Super::NativeDestruct();
}

void UMainMenuWidget::NativeTick(const FGeometry& AllGeometry, float DeltaTime)
{
	Super::NativeTick(AllGeometry, DeltaTime);

	// One-shot report of the content size (ADR-019 verification): the card is a
	// fixed 860x780 with 48/36 padding, so the stack has 764x708 available.
	// Headless runs may not have painted yet, so force one pre-pass with the
	// live scale before reading; warn loudly if a future row overflows again.
	if (bLoggedLayoutSize || !LayoutBox)
	{
		return;
	}
	++LayoutTickCounter;
	FVector2D Desired = LayoutBox->GetDesiredSize();
	if (Desired.Y <= 0.0f)
	{
		if (const TSharedPtr<SWidget> SlateBox = LayoutBox->GetCachedWidget())
		{
			SlateBox->MarkPrepassAsDirty();
			SlateBox->SlatePrepass(AllGeometry.Scale);
			Desired = LayoutBox->GetDesiredSize();
		}
	}
	if (Desired.Y <= 0.0f && LayoutTickCounter < 120)
	{
		return;
	}
	bLoggedLayoutSize = true;
	const FVector2D Viewport = AllGeometry.GetLocalSize();
	UE_LOG(LogTemp, Display, TEXT("SAOMMO menu: content=%.0fx%.0f, card content area=764x708, viewport=%.0fx%.0f"),
		Desired.X, Desired.Y, Viewport.X, Viewport.Y);
	if (Desired.Y > 708.0f || Desired.X > 764.0f)
	{
		UE_LOG(LogTemp, Warning, TEXT("SAOMMO menu: content overflows the card by %.0fx%.0f px - resize the card or trim the rows"),
			FMath::Max(0.0f, Desired.X - 764.0f), FMath::Max(0.0f, Desired.Y - 708.0f));
	}
}

void UMainMenuWidget::NativeOnFocusLost(const FFocusEvent& InFocusEvent)
{
	Super::NativeOnFocusLost(InFocusEvent);
	// Focus moved elsewhere (e.g. another overlay): stop capturing so no key
	// is silently swallowed by a menu the player is no longer looking at.
	if (!CaptureBinding.IsNone())
	{
		EndCapture();
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("Aufnahme abgebrochen.")));
		}
	}
}

void UMainMenuWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	auto MakeText = [this](const FString& Text, int32 Size, const FLinearColor& Color, bool bBold = false)
	{
		UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		Block->SetText(FText::FromString(Text));
		Block->SetColorAndOpacity(Color);
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
		return Block;
	};

	auto MakeButton = [this, &MakeText](const FString& Label, const FLinearColor& Color, int32 FontSize)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		Button->SetBackgroundColor(Color);
		Button->SetColorAndOpacity(FLinearColor::White);
		Button->SetContent(MakeText(Label, FontSize, FLinearColor::White, true));
		return Button;
	};

	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MainMenuCanvas"));
	WidgetTree->RootWidget = Canvas;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MainMenuBackground"));
	Background->SetBrushColor(MenuBackground);
	if (UCanvasPanelSlot* BackgroundSlot = Canvas->AddChildToCanvas(Background))
	{
		BackgroundSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BackgroundSlot->SetOffsets(FMargin(0.0f));
	}

	UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MainMenuCard"));
	// SConstraintCanvas places a point-anchored slot at
	// anchor + offset - size*alignment, so the size alone goes into the offset
	// and the alignment (0.5, 0.5) centers the card on the anchor point.
	Card->SetBrushColor(PanelBackground);
	Card->SetPadding(FMargin(48.0f, 36.0f));
	if (UCanvasPanelSlot* CardSlot = Canvas->AddChildToCanvas(Card))
	{
		CardSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CardSlot->SetOffsets(FMargin(0.0f, 0.0f, 860.0f, 780.0f));
	}

	UVerticalBox* Layout = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainMenuLayout"));
	Card->SetContent(Layout);
	LayoutBox = Layout;

	auto AddContent = [Layout](UWidget* Child, const FMargin& ContentPadding = FMargin(0.0f))
	{
		if (UVerticalBoxSlot* Slot = Layout->AddChildToVerticalBox(Child))
		{
			Slot->SetPadding(ContentPadding);
		}
	};

	UTextBlock* Eyebrow = MakeText(TEXT("DAS ABENTEUER BEGINNT"), 14, AccentColor, true);
	AddContent(Eyebrow, FMargin(0.0f, 0.0f, 0.0f, 5.0f));

	UTextBlock* Title = MakeText(TEXT("SAOMMO"), 54, PrimaryTextColor, true);
	AddContent(Title, FMargin(0.0f, 0.0f, 0.0f, 3.0f));

	UTextBlock* Subtitle = MakeText(TEXT("Deine Welt wartet."), 18, SecondaryTextColor);
	AddContent(Subtitle, FMargin(0.0f, 0.0f, 0.0f, 18.0f));

	UBorder* Divider = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuDivider"));
	Divider->SetBrushColor(AccentColor);
	USizeBox* DividerSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MenuDividerSize"));
	DividerSize->SetHeightOverride(2.0f);
	DividerSize->SetContent(Divider);
	AddContent(DividerSize, FMargin(0.0f, 0.0f, 0.0f, 16.0f));

	AddContent(MakeText(TEXT("GRAFIK & AUFLÖSUNG"), 15, AccentColor, true), FMargin(0.0f, 0.0f, 0.0f, 8.0f));

	auto AddSettingRow = [this, Layout, &MakeText](const FString& Label, const FString& WidgetName, TObjectPtr<UComboBoxString>& OutCombo)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* LabelText = MakeText(Label, 16, PrimaryTextColor);
		if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
		{
			LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 20.0f, 0.0f));
		}

		OutCombo = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), *WidgetName);
		if (UHorizontalBoxSlot* ComboSlot = Row->AddChildToHorizontalBox(OutCombo))
		{
			ComboSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		if (UVerticalBoxSlot* RowSlot = Layout->AddChildToVerticalBox(Row))
		{
			RowSlot->SetPadding(FMargin(0.0f, 6.0f));
		}
	};

	AddSettingRow(TEXT("Auflösung"), TEXT("ResolutionCombo"), ResolutionCombo);
	AddSettingRow(TEXT("Anzeigemodus"), TEXT("WindowModeCombo"), WindowModeCombo);
	AddSettingRow(TEXT("Grafikqualität"), TEXT("QualityCombo"), QualityCombo);
	AddSettingRow(TEXT("Render-Skalierung"), TEXT("RenderScaleCombo"), RenderScaleCombo);

	// --- STEUERUNG (ADR-019) -------------------------------------------------
	// Two columns keep the card inside a 720p window; six single-column rows
	// would push the SPIELEN button off screen.
	AddContent(MakeText(TEXT("STEUERUNG"), 15, AccentColor, true), FMargin(0.0f, 8.0f, 0.0f, 4.0f));

	UHorizontalBox* KeybindGrid = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("KeybindGrid"));
	UVerticalBox* KeybindLeft = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("KeybindLeft"));
	UVerticalBox* KeybindRight = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("KeybindRight"));
	if (UHorizontalBoxSlot* LeftSlot = KeybindGrid->AddChildToHorizontalBox(KeybindLeft))
	{
		LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* RightSlot = KeybindGrid->AddChildToHorizontalBox(KeybindRight))
	{
		RightSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		RightSlot->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));
	}
	AddContent(KeybindGrid, FMargin(0.0f, 0.0f, 0.0f, 2.0f));

	// One "action - key" row; the click arms the row for the next key press.
	auto AddKeybindRow = [this, &MakeText, &MakeButton](UVerticalBox* Column, const TCHAR* Id) -> UButton*
	{
		const FName BindingId(Id);
		const SAOMMOKeybinds::FBinding* Binding = nullptr;
		for (const SAOMMOKeybinds::FBinding& Candidate : SAOMMOKeybinds::GetRegistry())
		{
			if (Candidate.Id == BindingId)
			{
				Binding = &Candidate;
				break;
			}
		}
		if (!Binding || !Column)
		{
			return nullptr;
		}

		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* LabelText = MakeText(Binding->Label.ToString(), 15, PrimaryTextColor);
		if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
		{
			LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			LabelSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}

		UButton* KeyButton = MakeButton(KeyButtonText(Binding->Id), PrimaryButtonColor, 14);
		if (UHorizontalBoxSlot* KeySlot = Row->AddChildToHorizontalBox(KeyButton))
		{
			KeySlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		}
		if (UVerticalBoxSlot* RowSlot = Column->AddChildToVerticalBox(Row))
		{
			RowSlot->SetPadding(FMargin(0.0f, 3.0f));
		}
		KeyButtons.Add(Binding->Id, KeyButton);
		return KeyButton;
	};

	if (UButton* Button = AddKeybindRow(KeybindLeft, TEXT("Sprint")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeySprintClicked);
	}
	if (UButton* Button = AddKeybindRow(KeybindLeft, TEXT("Jump")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeyJumpClicked);
	}
	if (UButton* Button = AddKeybindRow(KeybindLeft, TEXT("Attack")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeyAttackClicked);
	}
	if (UButton* Button = AddKeybindRow(KeybindRight, TEXT("Interact")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeyInteractClicked);
	}
	if (UButton* Button = AddKeybindRow(KeybindRight, TEXT("Inventory")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeyInventoryClicked);
	}
	if (UButton* Button = AddKeybindRow(KeybindRight, TEXT("ToggleCamera")))
	{
		Button->OnClicked.AddDynamic(this, &UMainMenuWidget::OnKeyCameraClicked);
	}

	AddContent(MakeText(TEXT("Bewegen (WASD), Mausblick, Esc-Pause und C sind fest belegt."),
		12, SecondaryTextColor), FMargin(0.0f, 4.0f, 0.0f, 6.0f));

	UHorizontalBox* KeybindActions = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("KeybindActions"));
	UButton* ResetKeybindsButton = MakeButton(TEXT("STANDARD-TASTEN ZURÜCKSETZEN"), FLinearColor(0.30f, 0.30f, 0.33f, 1.0f), 13);
	ResetKeybindsButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnResetKeybindsClicked);
	if (UHorizontalBoxSlot* ResetSlot = KeybindActions->AddChildToHorizontalBox(ResetKeybindsButton))
	{
		ResetSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddContent(KeybindActions, FMargin(0.0f, 0.0f, 0.0f, 6.0f));

	UHorizontalBox* ActionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SettingsActions"));
	UButton* ApplyButton = MakeButton(TEXT("EINSTELLUNGEN ANWENDEN"), FLinearColor(0.20f, 0.27f, 0.30f, 1.0f), 14);
	ApplyButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnApplyClicked);
	if (UHorizontalBoxSlot* ApplySlot = ActionRow->AddChildToHorizontalBox(ApplyButton))
	{
		ApplySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddContent(ActionRow, FMargin(0.0f, 10.0f, 0.0f, 4.0f));

	StatusText = MakeText(TEXT("Einstellungen werden lokal gespeichert."), 12, SecondaryTextColor);
	AddContent(StatusText, FMargin(0.0f, 0.0f, 0.0f, 12.0f));

	UHorizontalBox* MainActions = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MainMenuActions"));
	PlayButton = MakeButton(TEXT("SPIELEN"), PrimaryButtonColor, 17);
	PlayButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnPlayClicked);
	if (UHorizontalBoxSlot* PlaySlot = MainActions->AddChildToHorizontalBox(PlayButton))
	{
		PlaySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		PlaySlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
	}

	UButton* QuitButton = MakeButton(TEXT("BEENDEN"), FLinearColor(0.37f, 0.16f, 0.12f, 1.0f), 14);
	QuitButton->OnClicked.AddDynamic(this, &UMainMenuWidget::OnQuitClicked);
	if (UHorizontalBoxSlot* QuitSlot = MainActions->AddChildToHorizontalBox(QuitButton))
	{
		QuitSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	AddContent(MainActions);
}

void UMainMenuWidget::PopulateVideoOptions()
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!Settings || !ResolutionCombo || !WindowModeCombo || !QualityCombo || !RenderScaleCombo)
	{
		return;
	}

	TArray<FIntPoint> Resolutions;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	const FIntPoint CurrentResolution = Settings->GetScreenResolution();
	if (Resolutions.IsEmpty())
	{
		Resolutions.Add(Settings->GetDesktopResolution());
	}
	if (!Resolutions.Contains(CurrentResolution))
	{
		Resolutions.Add(CurrentResolution);
	}
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.Y == B.Y ? A.X < B.X : A.Y < B.Y;
	});

	ResolutionCombo->ClearOptions();
	for (const FIntPoint& Resolution : Resolutions)
	{
		if (Resolution.X >= 800 && Resolution.Y >= 600)
		{
			ResolutionCombo->AddOption(ResolutionToString(Resolution));
		}
	}
	ResolutionCombo->SetSelectedOption(ResolutionToString(CurrentResolution));

	WindowModeCombo->AddOption(TEXT("Fenster"));
	WindowModeCombo->AddOption(TEXT("Randloses Vollbild"));
	WindowModeCombo->AddOption(TEXT("Exklusives Vollbild"));
	switch (Settings->GetFullscreenMode())
	{
	case EWindowMode::Windowed:
		WindowModeCombo->SetSelectedOption(TEXT("Fenster"));
		break;
	case EWindowMode::Fullscreen:
		WindowModeCombo->SetSelectedOption(TEXT("Exklusives Vollbild"));
		break;
	default:
		WindowModeCombo->SetSelectedOption(TEXT("Randloses Vollbild"));
		break;
	}

	const TCHAR* QualityNames[] = { TEXT("Niedrig"), TEXT("Mittel"), TEXT("Hoch"), TEXT("Episch") };
	for (const TCHAR* Name : QualityNames)
	{
		QualityCombo->AddOption(Name);
	}
	QualityCombo->SetSelectedIndex(FMath::Clamp(Settings->GetOverallScalabilityLevel(), 0, 3));

	RenderScaleCombo->AddOption(TEXT("60 %"));
	RenderScaleCombo->AddOption(TEXT("75 %"));
	RenderScaleCombo->AddOption(TEXT("85 %"));
	RenderScaleCombo->AddOption(TEXT("100 %"));
	float CurrentScale = 100.0f;
	float Normalized = 1.0f;
	float MinScale = 50.0f;
	float MaxScale = 100.0f;
	Settings->GetResolutionScaleInformationEx(Normalized, CurrentScale, MinScale, MaxScale);
	const int32 ScaleIndex = CurrentScale < 67.5f ? 0 : CurrentScale < 80.0f ? 1 : CurrentScale < 92.5f ? 2 : 3;
	RenderScaleCombo->SetSelectedIndex(ScaleIndex);
}

void UMainMenuWidget::ApplyVideoOptions()
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!Settings)
	{
		return;
	}

	FString WidthText;
	FString HeightText;
	if (ResolutionCombo && ResolutionCombo->GetSelectedOption().Split(TEXT(" x "), &WidthText, &HeightText))
	{
		const FIntPoint Resolution(FCString::Atoi(*WidthText), FCString::Atoi(*HeightText));
		if (Resolution.X >= 800 && Resolution.Y >= 600)
		{
			Settings->SetScreenResolution(Resolution);
		}
	}

	if (WindowModeCombo)
	{
		const FString Mode = WindowModeCombo->GetSelectedOption();
		if (Mode == TEXT("Fenster"))
		{
			Settings->SetFullscreenMode(EWindowMode::Windowed);
		}
		else if (Mode == TEXT("Exklusives Vollbild"))
		{
			Settings->SetFullscreenMode(EWindowMode::Fullscreen);
		}
		else
		{
			Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
		}
	}

	if (QualityCombo)
	{
		Settings->SetOverallScalabilityLevel(FMath::Clamp(QualityCombo->GetSelectedIndex(), 0, 3));
	}

	if (RenderScaleCombo)
	{
		static const float Scales[] = { 60.0f, 75.0f, 85.0f, 100.0f };
		const int32 Index = FMath::Clamp(RenderScaleCombo->GetSelectedIndex(), 0, static_cast<int32>(UE_ARRAY_COUNT(Scales)) - 1);
		Settings->SetResolutionScaleValueEx(Scales[Index]);
	}

	Settings->ApplySettings(false);
	Settings->SaveSettings();
}

void UMainMenuWidget::OnApplyClicked()
{
	ApplyVideoOptions();
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(TEXT("Einstellungen gespeichert.")));
	}
}

// --- STEUERUNG / Key-Rebinding (ADR-019) ------------------------------------

FString UMainMenuWidget::KeyButtonText(FName BindingId) const
{
	const FKey Key = SAOMMOKeybinds::GetKey(BindingId);
	return Key.IsValid() ? Key.GetDisplayName().ToString() : FString(TEXT("-"));
}

FString UMainMenuWidget::BindingLabel(FName BindingId) const
{
	for (const SAOMMOKeybinds::FBinding& Binding : SAOMMOKeybinds::GetRegistry())
	{
		if (Binding.Id == BindingId)
		{
			return Binding.Label.ToString();
		}
	}
	return BindingId.ToString();
}

void UMainMenuWidget::RefreshKeybindLabels()
{
	for (const TPair<FName, TObjectPtr<UButton>>& Pair : KeyButtons)
	{
		if (!Pair.Value)
		{
			continue;
		}
		UTextBlock* Label = Cast<UTextBlock>(Pair.Value->GetContent());
		if (!Label)
		{
			continue;
		}
		const FString Text = (Pair.Key == CaptureBinding)
			? FString(TEXT("TASTE DRÜCKEN ..."))
			: KeyButtonText(Pair.Key);
		Label->SetText(FText::FromString(Text));
	}
}

void UMainMenuWidget::BeginCapture(FName BindingId)
{
	CaptureBinding = BindingId;
	SAOMMOKeybinds::SetCapturing(true);
	RefreshKeybindLabels();
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(
			TEXT("Neue Taste oder Maustaste drücken ... (Esc bricht ab).")));
	}
}

void UMainMenuWidget::EndCapture()
{
	CaptureBinding = NAME_None;
	SAOMMOKeybinds::SetCapturing(false);
	RefreshKeybindLabels();
}

void UMainMenuWidget::CommitCapture(FKey Key)
{
	const FName BindingId = CaptureBinding;
	// Clear the capture state first: the labels below must show the *new* key.
	CaptureBinding = NAME_None;
	SAOMMOKeybinds::SetCapturing(false);
	if (BindingId.IsNone())
	{
		return;
	}

	FString Message;
	switch (SAOMMOKeybinds::SetKey(BindingId, Key))
	{
	case SAOMMOKeybinds::ESetKeyResult::Ok:
		Message = FString::Printf(TEXT("%s = %s gespeichert."),
			*BindingLabel(BindingId), *Key.GetDisplayName().ToString());
		{
			// Duplicates are allowed (except on the inventory row) but must be
			// visible: both actions would fire from one press.
			const TArray<FName> Conflicts = SAOMMOKeybinds::FindConflicts(BindingId, Key);
			if (!Conflicts.IsEmpty())
			{
				Message += FString::Printf(TEXT(" Achtung: %s wird auch für \"%s\" verwendet."),
					*Key.GetDisplayName().ToString(), *BindingLabel(Conflicts[0]));
			}
		}
		break;
	case SAOMMOKeybinds::ESetKeyResult::InventoryConflict:
		Message = TEXT("Die Inventartaste muss eindeutig sein - bitte eine andere Taste wählen.");
		break;
	default:
		Message = TEXT("Diese Taste kann nicht belegt werden (Esc und C sind reserviert).");
		break;
	}

	// Persist happened inside SetKey; now push the new keys into the live
	// mapping contexts (one Enhanced Input rebuild follows).
	if (AMainPlayerController* PC = Cast<AMainPlayerController>(GetOwningPlayer()))
	{
		PC->RefreshKeybinds();
	}
	RefreshKeybindLabels();
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Message));
	}
}

FReply UMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (CaptureBinding.IsNone())
	{
		return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	}
	// Escape cancels the capture instead of becoming a binding - and never
	// reaches the controller's pause shortcut while the capture flag is up.
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		EndCapture();
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(TEXT("Aufnahme abgebrochen.")));
		}
		return FReply::Handled();
	}
	CommitCapture(InKeyEvent.GetKey());
	return FReply::Handled();
}

FReply UMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (CaptureBinding.IsNone())
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	// Mouse buttons are bindable (Attack defaults to LMB). The wheel arrives
	// as OnMouseWheel and stays unbound on purpose.
	CommitCapture(InMouseEvent.GetEffectingButton());
	return FReply::Handled();
}

void UMainMenuWidget::OnKeySprintClicked()
{
	BeginCapture(TEXT("Sprint"));
}

void UMainMenuWidget::OnKeyJumpClicked()
{
	BeginCapture(TEXT("Jump"));
}

void UMainMenuWidget::OnKeyAttackClicked()
{
	BeginCapture(TEXT("Attack"));
}

void UMainMenuWidget::OnKeyInteractClicked()
{
	BeginCapture(TEXT("Interact"));
}

void UMainMenuWidget::OnKeyInventoryClicked()
{
	BeginCapture(TEXT("Inventory"));
}

void UMainMenuWidget::OnKeyCameraClicked()
{
	BeginCapture(TEXT("ToggleCamera"));
}

void UMainMenuWidget::OnResetKeybindsClicked()
{
	CaptureBinding = NAME_None;
	SAOMMOKeybinds::SetCapturing(false);
	SAOMMOKeybinds::ResetToDefaults();
	if (AMainPlayerController* PC = Cast<AMainPlayerController>(GetOwningPlayer()))
	{
		PC->RefreshKeybinds();
	}
	RefreshKeybindLabels();
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(TEXT("Tasten auf Standard zurückgesetzt.")));
	}
}

void UMainMenuWidget::OnPlayClicked()
{
	if (bIsStartingGame || !GetWorld())
	{
		return;
	}

	// Never carry an armed capture into the level (the flag would swallow the
	// controller's shortcuts there).
	EndCapture();

	ApplyVideoOptions();
	bIsStartingGame = true;
	if (PlayButton)
	{
		PlayButton->SetIsEnabled(false);
		if (UTextBlock* Label = Cast<UTextBlock>(PlayButton->GetContent()))
		{
			Label->SetText(FText::FromString(TEXT("WELT WIRD GELADEN ...")));
		}
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(TEXT("Starting Reach wird geladen ...")));
	}

	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Levels/StartingReach/L_StartingReach")));
}

void UMainMenuWidget::OnQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
