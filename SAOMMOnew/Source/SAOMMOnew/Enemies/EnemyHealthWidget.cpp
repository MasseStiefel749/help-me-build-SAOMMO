// Copyright Epic Games, Inc. All Rights Reserved.

#include "EnemyHealthWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"

TSharedRef<SWidget> UEnemyHealthWidget::RebuildWidget()
{
	// The tree must exist before the first TakeWidget: UUserWidget::RebuildWidget
	// reads WidgetTree->RootWidget here and only afterwards fires OnWidgetRebuilt
	// (NativeConstruct). A bar built in NativeConstruct would arrive too late and
	// the enemy health bar would never render - same defect as the main menu,
	// found during the ADR-019 layout verification.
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

void UEnemyHealthWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BuildLayout();

	Bar->SetPercent(FMath::Clamp(PendingFraction, 0.0f, 1.0f));
}

void UEnemyHealthWidget::BuildLayout()
{
	// Idempotent: RebuildWidget (first paint) and NativeConstruct both call it.
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("EnemyBar"));
	Bar->SetFillColorAndOpacity(FLinearColor(0.85f, 0.15f, 0.15f));
	WidgetTree->RootWidget = Bar;
}

void UEnemyHealthWidget::SetFraction(float InFraction)
{
	PendingFraction = FMath::Clamp(InFraction, 0.0f, 1.0f);
	if (Bar)
	{
		Bar->SetPercent(PendingFraction);
	}
}
