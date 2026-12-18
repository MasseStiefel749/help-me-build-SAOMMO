// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainPlayerController.h"
#include "SAOMMOnew.h"
#include "EnhancedInputSubsystems.h"
#include "KeybindSettings.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"
#include "Blueprint/UserWidget.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "UObject/ConstructorHelpers.h"
#include "PlayerCharacter.h"
#include "Sword.h"
#include "MainGameMode.h"
#include "VRCharacter.h"
#include "PlayerHudWidget.h"
#include "DeathScreenWidget.h"
#include "SAOCharacterCreatorWidget.h"
#include "SAOCharacterData.h"
#include "PlayerSaveGame.h"
#include "MainMenuWidget.h"
#include "PauseWidget.h"
#include "InventoryComponent.h"
#include "ProgressionComponent.h"

AMainPlayerController::AMainPlayerController()
{
	// Code-only HUD works with zero Editor setup; a Blueprint child can
	// override HudWidgetClass with a styled widget later.
	HudWidgetClass = UPlayerHudWidget::StaticClass();

	// ADR-017c: respawn class for XR sessions (defaults to the native VR pawn;
	// DoRespawn picks between this and CharacterClass via the shared gate).
	VRCharacterClass = AVRCharacter::StaticClass();

	// Fallback actions: same FObjectFinder defaults as the character, so the
	// transient mapping below always matches the pawn's bindings.
	static ConstructorHelpers::FObjectFinder<UInputAction> MoveObj(TEXT("/Game/Input/IA_Move"));
	static ConstructorHelpers::FObjectFinder<UInputAction> LookObj(TEXT("/Game/Input/IA_Look"));
	static ConstructorHelpers::FObjectFinder<UInputAction> JumpObj(TEXT("/Game/Input/IA_Jump"));
	static ConstructorHelpers::FObjectFinder<UInputAction> AttackObj(TEXT("/Game/Input/IA_Attack"));
	static ConstructorHelpers::FObjectFinder<UInputAction> ToggleCameraObj(TEXT("/Game/Input/IA_ToggleCamera"));
	static ConstructorHelpers::FObjectFinder<UInputAction> InteractObj(TEXT("/Game/Input/IA_Interact"));
	if (MoveObj.Succeeded()) { MoveAction = MoveObj.Object; }
	if (LookObj.Succeeded()) { LookAction = LookObj.Object; }
	if (JumpObj.Succeeded()) { JumpAction = JumpObj.Object; }
	if (AttackObj.Succeeded()) { AttackAction = AttackObj.Object; }
	if (ToggleCameraObj.Succeeded()) { ToggleCameraAction = ToggleCameraObj.Object; }
	if (InteractObj.Succeeded()) { InteractAction = InteractObj.Object; }
}

void AMainPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalPlayerController() && GetWorld() && GetWorld()->GetMapName().Contains(TEXT("L_MainMenu")))
	{
		UE_LOG(LogTemp, Display, TEXT("SAOMMO menu: creating startup widget on %s"), *GetWorld()->GetMapName());
		MainMenuWidget = CreateWidget<UMainMenuWidget>(this, UMainMenuWidget::StaticClass());
		if (MainMenuWidget)
		{
			MainMenuWidget->AddToViewport(500);
			MainMenuWidget->SetVisibility(ESlateVisibility::Visible);
			bShowMouseCursor = true;
			FInputModeUIOnly UIMode;
			UIMode.SetWidgetToFocus(MainMenuWidget->TakeWidget());
			SetInputMode(UIMode);
			UE_LOG(LogTemp, Display, TEXT("SAOMMO menu: widget added to viewport; input set to UI only"));
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("SAOMMO menu: CreateWidget failed"));
		}
		return;
	}
	EnsureHud();
	// Always enter gameplay with gameplay input. Opening the character creator
	// automatically on a fresh save used to pause the world and switch to
	// UIOnly before the player had a chance to control the pawn. The creator is
	// still available through C once the player is in game.
	if (IsLocalPlayerController())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
	// Cache current transform as default respawn so death doesn't drop to origin.
	if (RespawnTransform.Equals(FTransform::Identity))
	{
		if (APawn* P = GetPawn())
		{
			RespawnTransform = P->GetActorTransform();
		}
		else if (PlayerCameraManager)
		{
			// AController hides GetActorTransform() (private in 5.8), so fall back
			// to the camera transform. OnPossess() will overwrite this once a pawn exists.
			RespawnTransform = FTransform(GetControlRotation(), PlayerCameraManager->GetCameraLocation(), FVector::OneVector);
		}
		RespawnTransform.SetScale3D(FVector::OneVector);
	}

}

void AMainPlayerController::ShowCharacterCreator()
{
	if (!IsLocalPlayerController())
	{
		return;
	}
	if (!CreatorWidget)
	{
		CreatorWidget = CreateWidget<USAOCharacterCreatorWidget>(this, USAOCharacterCreatorWidget::StaticClass());
	}
	if (!CreatorWidget)
	{
		return;
	}
	if (!CreatorWidget->IsInViewport())
	{
		CreatorWidget->AddToViewport(300);
	}

	// Edit mode starts from the saved character; otherwise a fresh one.
	USAOCharacterData* Data = nullptr;
	if (UGameplayStatics::DoesSaveGameExist(TEXT("CharacterSave"), 0))
	{
		Data = Cast<USAOCharacterData>(UGameplayStatics::LoadGameFromSlot(TEXT("CharacterSave"), 0));
	}
	if (!Data)
	{
		Data = NewObject<USAOCharacterData>(this, TEXT("CharacterData"));
	}
	CreatorWidget->InitializeCreator(Data);

	// Freeze the world and hand input to the overlay.
	UGameplayStatics::SetGamePaused(GetWorld(), true);
	bShowMouseCursor = true;
	FInputModeUIOnly UIMode;
	UIMode.SetWidgetToFocus(CreatorWidget->TakeWidget());
	SetInputMode(UIMode);
}

void AMainPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (IsLocalPlayerController())
	{
		if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				int32 Added = 0;
				for (UInputMappingContext* Context : DefaultMappingContexts)
				{
					if (Context)
					{
						Subsystem->AddMappingContext(Context, 0);
						++Added;
					}
				}
				// No content mapping assigned (e.g. broken/unmigrated IMC
				// asset): fall back to the transient C++ mapping so the game
				// stays playable with zero Editor setup.
				if (Added == 0)
				{
					BuildFallbackMapping();
					if (FallbackMapping)
					{
						Subsystem->AddMappingContext(FallbackMapping, 0);
					}
				}
			}
		}
	}
}

void AMainPlayerController::BuildFallbackMapping()
{
	if (FallbackMapping)
	{
		return;
	}

	FallbackMapping = NewObject<UInputMappingContext>(this);
	if (!FallbackMapping)
	{
		return;
	}

	// NOTE: never hold the FEnhancedActionKeyMapping& returned by MapKey
	// across further MapKey calls (array realloc would dangle it — this
	// corrupted mappings before). Record indices, configure afterwards via
	// GetMapping(Index), whose indices stay stable.
	auto AddKey = [&](UInputAction* Action, const FKey& Key) -> int32
	{
		if (!Action)
		{
			return INDEX_NONE;
		}
		const int32 Index = FallbackMapping->GetMappings().Num();
		FallbackMapping->MapKey(Action, Key);
		return Index;
	};

	// Rebindable rows come from KeybindSettings (ADR-019): the persisted
	// override wins over the hardcoded default, so a changed key is active
	// from the very first mapping build after a restart.
	using namespace SAOMMOKeybinds;
	const int32 W = AddKey(MoveAction, EKeys::W);
	const int32 D = AddKey(MoveAction, EKeys::D);
	const int32 S = AddKey(MoveAction, EKeys::S);
	const int32 A = AddKey(MoveAction, EKeys::A);
	// Mouse as ONE Vector2D key (stock template pattern): separate MouseX /
	// MouseY axis keys inject on the wrong axis. Negate Y for standard look.
	const int32 Mouse = AddKey(LookAction, EKeys::Mouse2D);
	AddKey(JumpAction, GetKey(TEXT("Jump")));
	AddKey(AttackAction, GetKey(TEXT("Attack")));
	AddKey(ToggleCameraAction, GetKey(TEXT("ToggleCamera")));
	AddKey(InteractAction, GetKey(TEXT("Interact")));
	// Second IA_Interact mapping: the inventory key. APlayerCharacter::
	// OnInteract routes a fresh press of exactly this key straight to the
	// inventory and only interacts otherwise, so both rows stay independently
	// rebindable without a second action asset (ADR-019 §G).
	AddKey(InteractAction, GetKey(TEXT("Inventory")));

	auto Negate = [&](int32 Index, bool bX, bool bY)
	{
		if (Index == INDEX_NONE)
		{
			return;
		}
		UInputModifierNegate* Neg = NewObject<UInputModifierNegate>(FallbackMapping);
		Neg->bX = bX;
		Neg->bY = bY;
		Neg->bZ = false;
		FallbackMapping->GetMapping(Index).Modifiers.Add(Neg);
	};

	// Digital keys inject (1,0) into 2D actions, so W/S must first swizzle
	// the press onto Y (without this both go right). S additionally negates.
	auto SwizzleY = [&](int32 Index)
	{
		if (Index == INDEX_NONE)
		{
			return;
		}
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(FallbackMapping);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		FallbackMapping->GetMapping(Index).Modifiers.Add(Swizzle);
	};

	// S = backward (-Y), A = left (-X), mouse pitch negated for standard look.
	SwizzleY(W);
	SwizzleY(S);
	Negate(S, false, true);
	Negate(A, true, false);
	Negate(Mouse, false, true);
	(void)D;
}

void AMainPlayerController::RefreshKeybinds()
{
	using namespace SAOMMOKeybinds;

	if (FallbackMapping)
	{
		ApplyKeyToAction(FallbackMapping, JumpAction, TEXT("Jump"));
		ApplyKeyToAction(FallbackMapping, AttackAction, TEXT("Attack"));
		ApplyKeyToAction(FallbackMapping, ToggleCameraAction, TEXT("ToggleCamera"));
		// Two mappings share IA_Interact: 0 = world interaction, 1 = inventory.
		ApplyKeyToAction(FallbackMapping, InteractAction, TEXT("Interact"), 0);
		ApplyKeyToAction(FallbackMapping, InteractAction, TEXT("Inventory"), 1);
	}
	else
	{
		// Asset IMCs are content: mutating them in place would risk saving a
		// modified package, and this project's live path is the code fallback.
		UE_LOG(LogTemp, Warning,
			TEXT("SAOMMO input: keybind refresh skipped, asset mapping contexts are in use"));
	}

	if (APlayerCharacter* Possessed = Cast<APlayerCharacter>(GetPawn()))
	{
		Possessed->RefreshSprintKeybind();
	}

	// One rebuild for every mutation above; Enhanced Input re-reads the
	// mapping contexts live when it processes the request.
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Subsystem->RequestRebuildControlMappings();
		}
	}
}

void AMainPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// Second chance for the HUD (covers any init-order edge in BeginPlay).
	EnsureHud();

	if (InPawn)
	{
		InPawn->OnDestroyed.AddDynamic(this, &AMainPlayerController::OnPawnDestroyed);
		// Update respawn to last possessed location if still identity (first spawn / checkpoint-less run).
		if (RespawnTransform.Equals(FTransform::Identity) || RespawnTransform.GetLocation().IsNearlyZero())
		{
			RespawnTransform = InPawn->GetActorTransform();
			RespawnTransform.SetScale3D(FVector::OneVector);
		}
	}
}

void AMainPlayerController::SetRespawnTransform(const FTransform& NewRespawn)
{
	RespawnTransform = NewRespawn;
}

void AMainPlayerController::EnsureHud()
{
	// Code-only HUD for local players; polls the pawn so it survives respawn.
	// NOTE: TSubclassOf truthiness via .Get() — earlier `*HudWidgetClass`
	// form silently skipped this whole block (no HUD, no crosshair, no log).
	if (!IsLocalPlayerController() || HudWidget || HudWidgetClass.Get() == nullptr)
	{
		UE_LOG(LogGame, Display, TEXT("HUD: skip (local=%d has=%d class=%s)"),
			(int32)IsLocalPlayerController(), HudWidget ? 1 : 0,
			HudWidgetClass.Get() ? *HudWidgetClass.Get()->GetName() : TEXT("null"));
		return;
	}

	HudWidget = CreateWidget<UPlayerHudWidget>(this, HudWidgetClass.Get());
	if (HudWidget)
	{
		HudWidget->AddToViewport(100);
		UE_LOG(LogGame, Display, TEXT("HUD: created, in viewport=%d"),
			HudWidget->IsInViewport() ? 1 : 0);
	}
	else
	{
		UE_LOG(LogGame, Warning, TEXT("HUD: CreateWidget returned null"));
	}
}

void AMainPlayerController::ToggleInventory()
{
	if (HudWidget)
	{
		HudWidget->ToggleInventory();
		UE_LOG(LogGame, Display, TEXT("SAOMMO input: ToggleInventory ran, open=%d"),
			HudWidget->IsInventoryOpen() ? 1 : 0);
	}
	else
	{
		UE_LOG(LogGame, Warning, TEXT("SAOMMO input: ToggleInventory has no HUD"));
	}
}

bool AMainPlayerController::IsInventoryOpen() const
{
	return HudWidget && HudWidget->IsInventoryOpen();
}

void AMainPlayerController::TogglePauseMenu()
{
	if (!IsLocalPlayerController() || !GetWorld())
	{
		return;
	}

	if (IsPaused())
	{
		SetPause(false);
		if (PauseWidget)
		{
			PauseWidget->HidePause();
		}
		FInputModeGameOnly GameMode;
		SetInputMode(GameMode);
		bShowMouseCursor = false;
	}
	else
	{
		if (!PauseWidget)
		{
			PauseWidget = CreateWidget<UPauseWidget>(this, UPauseWidget::StaticClass());
		}
		if (!PauseWidget)
		{
			return;
		}
		SetPause(true);
		PauseWidget->ShowPause();
		FInputModeUIOnly UIMode;
		UIMode.SetWidgetToFocus(PauseWidget->TakeWidget());
		SetInputMode(UIMode);
		bShowMouseCursor = true;
	}
}

bool AMainPlayerController::IsPauseMenuOpen() const
{
	return PauseWidget && PauseWidget->IsPauseShown();
}

bool AMainPlayerController::SaveProgress()
{
	// NOTE: locals intentionally NOT named Pawn/Character: AController owns
	// members with those names and C4458 is an error in this build.
	APawn* TargetPawn = GetPawn();
	const APlayerCharacter* TargetCharacter = Cast<APlayerCharacter>(TargetPawn);
	if (!TargetPawn || !TargetCharacter)
	{
		return false;
	}

	UPlayerSaveGame* Save = Cast<UPlayerSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UPlayerSaveGame::StaticClass()));
	if (!Save)
	{
		return false;
	}

	Save->SlotName = SaveSlotName;
	const FTransform PawnTransform = TargetPawn->GetActorTransform();
	Save->PlayerLocation = PawnTransform.GetLocation();
	Save->PlayerRotation = PawnTransform.Rotator();
	Save->PlayerHealth = TargetCharacter->GetHealth();
	if (const UInventoryComponent* Inv = TargetCharacter->GetInventory())
	{
		Save->Inventory = Inv->Items;
	}
	if (const UProgressionComponent* Prog = TargetCharacter->GetProgression())
	{
		Save->Level = Prog->Level;
		Save->Experience = Prog->Experience;
		Save->SwordUpgradeLevel = Prog->SwordUpgradeLevel;
	}

	return UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, 0);
}

bool AMainPlayerController::LoadProgress()
{
	if (!UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		return false;
	}

	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0);
	UPlayerSaveGame* Save = Cast<UPlayerSaveGame>(Loaded);
	APawn* TargetPawn = GetPawn();
	APlayerCharacter* TargetCharacter = Cast<APlayerCharacter>(TargetPawn);
	if (!Save || !TargetPawn || !TargetCharacter)
	{
		return false;
	}

	const FTransform SavedTransform(Save->PlayerRotation, Save->PlayerLocation, FVector::OneVector);
	TargetPawn->SetActorLocationAndRotation(Save->PlayerLocation, Save->PlayerRotation, false, nullptr, ETeleportType::TeleportPhysics);
	TargetCharacter->SetHealth(Save->PlayerHealth);
	if (UInventoryComponent* Inv = TargetCharacter->GetInventory())
	{
		Inv->SetItems(Save->Inventory);
	}
	if (UProgressionComponent* Prog = TargetCharacter->GetProgression())
	{
		Prog->SetProgress(Save->Level, Save->Experience);
		// Gear upgrades are part of progression (ADR-018); the sword re-derives
		// its damage from the level right after the load.
		Prog->SwordUpgradeLevel = Save->SwordUpgradeLevel;
		TargetCharacter->ApplySwordUpgrade();
	}
	// Loading doubles as a checkpoint: dying after a load returns here.
	RespawnTransform = SavedTransform;
	RespawnTransform.SetScale3D(FVector::OneVector);
	return true;
}

void AMainPlayerController::OnPawnDestroyed(AActor* DestroyedActor)
{
	// S04-P07 Randfall "doppelte Todesmeldung": Destroyed-Events koennen mehrmals
	// feuern — ohne Guard gaebe es Overlay + Respawn-Timer doppelt. Bereits
	// wartender Respawn nutzt den bestehenden Timer, kein zweiter Anlauf.
	if (bPendingRespawn)
	{
		return;
	}
	// Death beat: show the overlay first; the respawn is driven by the
	// player (any key press - see InputKey) with RespawnDelay as the
	// no-input fallback, so "die" and "restart" read as two distinct
	// moments (Band 3 §13/§14).
	if (RespawnDelay > 0.0f && IsLocalPlayerController() && GetWorld())
	{
		if (!DeathScreen)
		{
			DeathScreen = CreateWidget<UDeathScreenWidget>(this, UDeathScreenWidget::StaticClass());
		}
		if (DeathScreen)
		{
			bPendingRespawn = true;
			BeginDeathScreen();
			GetWorld()->GetTimerManager().SetTimer(
				RespawnTimer, this, &AMainPlayerController::DoRespawn, RespawnDelay, false);
			return;
		}
	}
	DoRespawn();
}

bool AMainPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Death screen: any key press ends the wait and respawns right away.
	if (bPendingRespawn && Params.Event == IE_Pressed)
	{
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearTimer(RespawnTimer);
		}
		DoRespawn();
		return true;
	}
	// While the settings menu is capturing the next binding (ADR-019) the
	// controller's own shortcuts are suspended: the widget consumes the key
	// itself when it has focus, and this guard covers the keys that would
	// otherwise still reach the game and fire pause or creator.
	if (SAOMMOKeybinds::IsCapturing() && Params.Event == IE_Pressed &&
		(Params.Key == EKeys::Escape || Params.Key == EKeys::C ||
			Params.Key == SAOMMOKeybinds::GetKey(TEXT("Inventory"))))
	{
		return true;
	}
	// Character creator toggle: C opens it in game. While the overlay is
	// open input runs in UIOnly mode (keys never reach this path - the
	// CANCEL button / CONFIRM close it), so C can't fight with name typing.
	if (!bPendingRespawn && Params.Event == IE_Pressed && Params.Key == EKeys::C)
	{
		ShowCharacterCreator();
		return true;
	}
	// Pause toggle: Esc pauses outside death/creator overlays (standard).
	if (!bPendingRespawn && Params.Event == IE_Pressed && Params.Key == EKeys::Escape)
	{
		if (!CreatorWidget || !CreatorWidget->IsInViewport())
		{
			TogglePauseMenu();
			return true;
		}
	}
	return Super::InputKey(Params);
}

void AMainPlayerController::BeginDeathScreen()
{
	if (!DeathScreen)
	{
		return;
	}
	if (!DeathScreen->IsInViewport())
	{
		DeathScreen->AddToViewport(200);
	}
	DeathScreen->ShowDeath();
}

void AMainPlayerController::DoRespawn()
{
	bPendingRespawn = false;

	// ADR-017c: while an XR session is active, respawn into the VR pawn — the
	// same shared gate AMainGameMode uses for the initial pawn choice. The
	// desktop path below is unchanged (CharacterClass, then GameMode fallback).
	// Audit G5: the VR branch is only reachable once the VR pawn has a death
	// flow (backlog #15); OnPawnDestroyed itself is pawn-type-agnostic.
	UClass* SpawnClass = nullptr;
	if (AVRCharacter::IsXRSessionActive())
	{
		SpawnClass = VRCharacterClass ? VRCharacterClass.Get() : AVRCharacter::StaticClass();
	}
	else
	{
		TSubclassOf<APlayerCharacter> DesktopClass = CharacterClass;
		if (!DesktopClass)
		{
			if (const AMainGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AMainGameMode>() : nullptr)
			{
				DesktopClass = GameMode->DefaultCharacterClass;
			}
		}
		SpawnClass = DesktopClass.Get();
	}

	if (!SpawnClass)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (APawn* Respawned = World->SpawnActor<APawn>(SpawnClass, RespawnTransform))
		{
			Possess(Respawned);
			// Back in the fight: drop the death overlay.
			if (DeathScreen)
			{
				DeathScreen->RemoveFromParent();
			}
		}
	}
}
