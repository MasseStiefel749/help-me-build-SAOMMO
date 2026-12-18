// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Enemies/EnemyHealthWidget.h"
#include "UI/DeathScreenWidget.h"
#include "UI/MainMenuWidget.h"
#include "UI/PauseWidget.h"
#include "UI/PlayerHudWidget.h"
#include "UI/SAOCharacterCreatorWidget.h"

#if WITH_AUTOMATION_TESTS

/**
 *  Rendering contract (ADR-019): a code-only widget tree must exist before the
 *  first TakeWidget. UUserWidget::RebuildWidget reads WidgetTree->RootWidget
 *  (null root -> empty SSpacer fallback) and only afterwards fires
 *  OnWidgetRebuilt -> NativeConstruct, so a tree built in NativeConstruct never
 *  reaches the viewport. Every widget below builds its tree in code (no
 *  Blueprint asset), which is why they all override RebuildWidget - this test
 *  fails if one of them slides back into the old pattern.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSAOMMORebuildWidgetTreeTest,
	"SAOMMOnew.UI.RebuildWidgetBuildsTreeBeforeFirstTakeWidget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSAOMMORebuildWidgetTreeTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Label;
		UUserWidget* (*Make)();
		const TCHAR* RootName;
	};

	const FCase Cases[] =
	{
		{ TEXT("main menu"),     []() -> UUserWidget* { return NewObject<UMainMenuWidget>(); },           TEXT("MainMenuCanvas") },
		{ TEXT("HUD"),           []() -> UUserWidget* { return NewObject<UPlayerHudWidget>(); },          TEXT("HudCanvas") },
		{ TEXT("pause menu"),    []() -> UUserWidget* { return NewObject<UPauseWidget>(); },              TEXT("PauseCanvas") },
		{ TEXT("death screen"),  []() -> UUserWidget* { return NewObject<UDeathScreenWidget>(); },        TEXT("DeathCanvas") },
		{ TEXT("creator"),       []() -> UUserWidget* { return NewObject<USAOCharacterCreatorWidget>(); }, TEXT("CreatorCanvas") },
		{ TEXT("enemy bar"),     []() -> UUserWidget* { return NewObject<UEnemyHealthWidget>(); },        TEXT("EnemyBar") },
	};

	for (const FCase& Case : Cases)
	{
		UUserWidget* Widget = Case.Make();
		if (!TestNotNull(*FString::Printf(TEXT("%s: widget created"), Case.Label), Widget))
		{
			continue;
		}

		// The one call that used to find no tree: TakeWidget -> RebuildWidget.
		Widget->TakeWidget();

		UWidgetTree* Tree = Widget->WidgetTree;
		if (!TestNotNull(*FString::Printf(TEXT("%s: widget tree exists after TakeWidget"), Case.Label), Tree))
		{
			continue;
		}

		UWidget* Root = Tree->RootWidget;
		TestNotNull(*FString::Printf(TEXT("%s: root widget built before the first paint"), Case.Label), Root);
		TestNotNull(*FString::Printf(TEXT("%s: root widget named %s"), Case.Label, Case.RootName),
			Widget->GetWidgetFromName(FName(Case.RootName)));
	}

	return true;
}

#endif // WITH_AUTOMATION_TESTS
