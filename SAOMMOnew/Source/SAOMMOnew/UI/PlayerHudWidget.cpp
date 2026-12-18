// Copyright Epic Games, Inc. All Rights Reserved.

#include "PlayerHudWidget.h"
#include "SAOMMOnew.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "PlayerCharacter.h"
#include "ProgressionComponent.h"
#include "InteractionComponent.h"
#include "InventoryComponent.h"
#include "KeybindSettings.h"
#include "Sword.h"

TSharedRef<SWidget> UPlayerHudWidget::RebuildWidget()
{
	// The tree must exist before the first TakeWidget: UUserWidget::RebuildWidget
	// reads WidgetTree->RootWidget here and only afterwards fires OnWidgetRebuilt
	// (NativePreConstruct/NativeConstruct). A tree built in NativeConstruct would
	// arrive too late - the viewport would show the empty fallback and the HUD
	// would never render (same defect as the menu, found during ADR-019).
	// Initialize() is idempotent, and BuildHudLayout() guards against a second run.
	if (!WidgetTree)
	{
		Initialize();
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildHudLayout();
	}
	return Super::RebuildWidget();
}

void UPlayerHudWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BuildHudLayout();
	RefreshControlHints();

	SetStats(1.0f, 1.0f, 1, 0.0f, FString());
	UE_LOG(LogGame, Display, TEXT("HUD: constructed (bar=%d cross=%d inv=%d)"),
		HealthBar ? 1 : 0, Crosshair ? 1 : 0, InvBorder ? 1 : 0);
}

void UPlayerHudWidget::BuildHudLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HudCanvas"));
		WidgetTree->RootWidget = Canvas;

		// Stats block, top-left.
		UVerticalBox* Stats = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HudStats"));
		HealthBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HealthBar"));
		HealthText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HealthText"));
		LevelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LevelText"));
		FocusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("FocusText"));
		Stats->AddChildToVerticalBox(HealthBar);
		Stats->AddChildToVerticalBox(HealthText);
		Stats->AddChildToVerticalBox(LevelText);
		Stats->AddChildToVerticalBox(FocusText);

		// Center crosshair for aiming swings and E-interactions.
		Crosshair = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Crosshair"));
		Crosshair->SetText(FText::FromString(TEXT("+")));
		Crosshair->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.9f));
		Crosshair->SetJustification(ETextJustify::Center);
		// Scale around the widget centre: the default pivot (0, 0) would push
		// the 2x-scaled glyph down-right out of the screen centre.
		Crosshair->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Crosshair->SetRenderScale(FVector2D(2.0f, 2.0f));

		if (Canvas)
		{
			if (UCanvasPanelSlot* StatsSlot = Canvas->AddChildToCanvas(Stats))
			{
				StatsSlot->SetAnchors(FAnchors(0.0f, 0.0f));
				StatsSlot->SetOffsets(FMargin(20.0f, 20.0f, 320.0f, 140.0f));
			}
			if (UCanvasPanelSlot* CrossSlot = Canvas->AddChildToCanvas(Crosshair))
			{
				CrossSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
				// SConstraintCanvas: position = anchor + offset - size*alignment,
				// so the size alone goes in the offset (a half-size offset would
				// shift the crosshair up-left by half its size - ADR-019 menu fix).
				CrossSlot->SetOffsets(FMargin(0.0f, 0.0f, 24.0f, 32.0f));
				CrossSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			}
		}

		// Inventory screen: dark centered panel, hidden until toggled.
		InvBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InvBorder"));
		InvBorder->SetBrushColor(FLinearColor(0.02f, 0.03f, 0.05f, 0.92f));
		InvBorder->SetPadding(FMargin(24.0f));
		InventoryPanel = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryPanel"));
		InvTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InvTitle"));
		InvTitle->SetColorAndOpacity(FLinearColor(0.4f, 0.9f, 1.0f));
		InvBody = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InvBody"));
		InvBody->SetColorAndOpacity(FLinearColor(0.92f, 0.92f, 0.92f));
		// The control-hint line is much wider than the panel: without wrapping
		// it ran past the border and off the right screen edge (ADR-019 visual
		// check, 1920x1080 viewport).
		InvBody->SetAutoWrapText(true);
		InventoryPanel->AddChildToVerticalBox(InvTitle);
		InventoryPanel->AddChildToVerticalBox(InvBody);
		InvBorder->SetContent(InventoryPanel);
		InvBorder->SetVisibility(ESlateVisibility::Collapsed);

		if (Canvas)
		{
			if (UCanvasPanelSlot* InvSlot = Canvas->AddChildToCanvas(InvBorder))
			{
				InvSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
				// Same centering rule as the crosshair: size only, alignment centers.
				// Height 640 (not 420) so the wrapped control-hint line and a longer
				// item list stay inside the panel instead of running past its edge.
				InvSlot->SetOffsets(FMargin(0.0f, 0.0f, 520.0f, 640.0f));
				InvSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			}
		}

		// The title carries key names, so fill it here and not only in
		// NativeConstruct: the tree is already painted by then, and a bare
		// TakeWidget (automation) never runs NativeConstruct at all.
		RefreshControlHints();
	}
}

/**
 *  Reads the rebindable rows (KeybindSettings, ADR-019) into the equipment
 *  title, the focus prefix and the control-hints line. The HUD used to name
 *  E / I / V / Shift / LMB literally, which became wrong the moment the
 *  settings menu could change them (ADR-019 §G, migration row #32).
 */
void UPlayerHudWidget::RefreshControlHints()
{
	using namespace SAOMMOKeybinds;

	InteractKeyName = GetKey(TEXT("Interact")).GetDisplayName().ToString();
	const FString InventoryKey = GetKey(TEXT("Inventory")).GetDisplayName().ToString();
	const FString AttackKey = GetKey(TEXT("Attack")).GetDisplayName().ToString();
	const FString CameraKey = GetKey(TEXT("ToggleCamera")).GetDisplayName().ToString();
	const FString SprintKey = GetKey(TEXT("Sprint")).GetDisplayName().ToString();

	if (InvTitle)
	{
		InvTitle->SetText(FText::FromString(
			FString::Printf(TEXT("EQUIPMENT  (%s / %s to close)"), *InteractKeyName, *InventoryKey)));
	}

	// WASD and mouse look stay fixed (ADR-019 §B); every named key comes from
	// the registry, so the line follows a rebind instead of going stale.
	ControlHintsLine = FString::Printf(
		TEXT("WASD move · Mouse look · %s attack · %s interact · %s camera · %s sprint · %s inventory"),
		*AttackKey, *InteractKeyName, *CameraKey, *SprintKey, *InventoryKey);
}

void UPlayerHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Poll the possessed character; HUD stays valid across
	// death/respawn because it re-resolves the pawn every tick.
	APawn* Pawn = GetOwningPlayerPawn();
	const APlayerCharacter* Character = Cast<APlayerCharacter>(Pawn);
	{
		static bool bLoggedOnce = false;
		if (!bLoggedOnce)
		{
			bLoggedOnce = true;
			UE_LOG(LogGame, Display, TEXT("HUD: first tick, pawn=%s"),
				Pawn ? *Pawn->GetName() : TEXT("none"));
		}
	}
	if (!Character)
	{
		return;
	}

	float MaxHealth = 1.0f;
	float CurrentHealth = 0.0f;
	int32 Level = 1;
	float Experience = 0.0f;
	FString FocusName;

	// Health via TakeDamage-clamped values exposed on the character.
	// (UProperties are private-readable; use the HUD update with polling
	// through the public getters below if extended.)
	CurrentHealth = Character->GetHealth();
	MaxHealth = Character->GetMaxHealth();

	if (const UProgressionComponent* Prog = Character->GetProgression())
	{
		Level = Prog->Level;
		Experience = Prog->Experience;
	}
	if (const UInteractionComponent* Interaction = Character->GetInteraction())
	{
		if (AActor* Focused = Interaction->GetFocusedActor())
		{
			// GetActorLabel() is editor-only; GetName() works in game builds.
			FocusName = Focused->GetName();
		}
	}

	SetStats(CurrentHealth, MaxHealth, Level, Experience, FocusName);
}

void UPlayerHudWidget::ToggleInventory()
{
	bInventoryOpen = !bInventoryOpen;
	if (InvBorder)
	{
		InvBorder->SetVisibility(bInventoryOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (bInventoryOpen)
	{
		RefreshInventory();
	}
}

void UPlayerHudWidget::RefreshInventory()
{
	// Fresh key names first: the hint line at the bottom has to match the
	// bindings the player is actually using (ADR-019 §G).
	RefreshControlHints();

	if (!InvBody)
	{
		return;
	}

	const APlayerCharacter* Character = Cast<APlayerCharacter>(GetOwningPlayerPawn());
	if (!Character)
	{
		InvBody->SetText(FText::FromString(TEXT("(no character)")));
		return;
	}

	FString Body;
	int32 Level = 1;
	float Experience = 0.0f;
	float PerLevel = 100.0f;
	if (const UProgressionComponent* Prog = Character->GetProgression())
	{
		Level = Prog->Level;
		Experience = Prog->Experience;
		PerLevel = Prog->ExperiencePerLevel;
	}
	Body += FString::Printf(TEXT("Lv %d   XP %.0f / %.0f\n"), Level, Experience, PerLevel);
	Body += FString::Printf(TEXT("HP %.0f / %.0f\n\n"), Character->GetHealth(), Character->GetMaxHealth());

	if (const ASword* Sword = Character->GetEquippedSword())
	{
		Body += FString::Printf(TEXT("Weapon: Sword  (DMG %.0f)\n\n"), Sword->Damage);
	}
	else
	{
		Body += TEXT("Weapon: -\n\n");
	}

	Body += TEXT("--- Inventory ---\n");
	bool bAny = false;
	if (const UInventoryComponent* Inv = Character->GetInventory())
	{
		for (const FInventoryItem& Item : Inv->Items)
		{
			if (Item.Count <= 0)
			{
				continue;
			}
			bAny = true;
			const FString Name = Item.DisplayName.IsEmpty() ? Item.ItemId.ToString() : Item.DisplayName.ToString();
			Body += FString::Printf(TEXT("%s  x%d\n"), *Name, Item.Count);
		}
	}
	if (!bAny)
	{
		Body += TEXT("(empty — kill enemies, grab pickups)\n");
	}

	Body += TEXT("\n");
	Body += ControlHintsLine;
	InvBody->SetText(FText::FromString(Body));
}

void UPlayerHudWidget::SetStats(float CurrentHealth, float MaxHealth, int32 Level, float Experience, const FString& FocusName)
{
	const float Denom = FMath::Max(1.0f, MaxHealth);
	if (HealthBar)
	{
		HealthBar->SetPercent(FMath::Clamp(CurrentHealth / Denom, 0.0f, 1.0f));
	}
	if (HealthText)
	{
		HealthText->SetText(FText::FromString(FString::Printf(TEXT("HP %.0f / %.0f"), CurrentHealth, MaxHealth)));
	}
	if (LevelText)
	{
		LevelText->SetText(FText::FromString(FString::Printf(TEXT("Lv %d  XP %.0f"), Level, Experience)));
	}
	if (FocusText)
	{
		// Focus hint names the current interact key (KeybindSettings), so it
		// stays correct after a rebind; "E" only before the first refresh.
		const FString FocusKey = InteractKeyName.IsEmpty() ? FString(TEXT("E")) : InteractKeyName;
		FocusText->SetText(FText::FromString(
			FocusName.IsEmpty() ? FString() : FString::Printf(TEXT("[%s] %s"), *FocusKey, *FocusName)));
	}
}
