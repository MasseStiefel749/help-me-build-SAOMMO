// Copyright Epic Games, Inc. All Rights Reserved.

#include "PlayerCharacter.h"
#include "SAOMMOnew.h"
#include "MainPlayerController.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Engine/LocalPlayer.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Kismet/GameplayStatics.h"
#include "SAOCharacterData.h"
#include "Engine/SkeletalMesh.h"
#include "Sword.h"
#include "CombatComponent.h"
#include "InventoryComponent.h"
#include "ProgressionComponent.h"
#include "InteractionComponent.h"
#include "KeybindSettings.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

APlayerCharacter::APlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(35.0f, 90.0f);

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = ThirdPersonBoomLength;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->bUsePawnControlRotation = false;

	InputFrame = CreateDefaultSubobject<UInputFrameComponent>(TEXT("InputFrame"));

	CombatComponent = CreateDefaultSubobject<UCombatComponent>(TEXT("CombatComponent"));

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	ProgressionComponent = CreateDefaultSubobject<UProgressionComponent>(TEXT("ProgressionComponent"));

	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));

	DefaultSwordClass = ASword::StaticClass();

	// Fallback input actions so the pawn is playable with zero Blueprint
	// setup. All six assets exist and load (verified headless); a Blueprint
	// child may still override any of them.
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

	// Visible body: Manny mesh (verified loadable headless). A Blueprint
	// child may override mesh/anim; without this the pawn is invisible
	// (capsule collision never renders).
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"));
	if (BodyMesh.Succeeded() && GetMesh())
	{
		GetMesh()->SetSkeletalMesh(BodyMesh.Object);
		GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
		GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	}

	// Locomotion anim: Unarmed ABP shares the Manny skeleton (verified from
	// asset references). Guarded like the mesh; falls back to reference pose.
	static ConstructorHelpers::FClassFinder<UAnimInstance> BodyAnim(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	if (BodyAnim.Succeeded() && GetMesh())
	{
		GetMesh()->SetAnimInstanceClass(BodyAnim.Class);
	}
}

void APlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	CurrentHealth = MaxHealth;
	UpdateCameraAttachment();

	// Appearance from the character creator: body mesh, animation class and
	// material tint come from the saved customization (before the sword
	// attaches, so the socket query runs on the final mesh).
	if (UGameplayStatics::DoesSaveGameExist(TEXT("CharacterSave"), 0))
	{
		if (USAOCharacterData* Appearance = Cast<USAOCharacterData>(
			UGameplayStatics::LoadGameFromSlot(TEXT("CharacterSave"), 0)))
		{
			Appearance->ApplyToMesh(GetMesh());
			if (TSubclassOf<UAnimInstance> AnimClass = Appearance->GetAnimClass())
			{
				GetMesh()->SetAnimInstanceClass(AnimClass);
			}
		}
	}

	if (InputFrame)
	{
		InputFrame->CurrentFrame.SourceDevice = EInputDevice::KeyboardMouse;
	}

	if (DefaultSwordClass && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		EquippedSword = GetWorld()->SpawnActor<ASword>(DefaultSwordClass, GetActorTransform(), Params);
		if (EquippedSword)
		{
			// Prefer hand socket if skeletal mesh has it; fall back to root for blockout.
			if (USkeletalMeshComponent* Skel = GetMesh())
			{
				if (Skel->DoesSocketExist(TEXT("hand_rSocket")) || Skel->DoesSocketExist(TEXT("hand_r")))
				{
					const FName Socket = Skel->DoesSocketExist(TEXT("hand_rSocket")) ? TEXT("hand_rSocket") : TEXT("hand_r");
					EquippedSword->AttachToComponent(Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
				}
				else
				{
					EquippedSword->AttachToComponent(Skel, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
				}
			}
			else
			{
				EquippedSword->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			}
			EquippedSword->SetOwnerActor(this);
			if (CombatComponent)
			{
				CombatComponent->SetSword(EquippedSword);
			}
			// Gear-upgrade levels live on the progression component; a freshly
			// spawned sword starts at base damage, so re-apply here (ADR-018).
			ApplySwordUpgrade();
		}
	}
	// SAOMMO starter armor (V5 Priority A, stage 1): socket-attached plates that
	// ride the Manny bones — no skinning needed, animations keep working.
	// Meshes are joint-centered, so zero-offset attach places them correctly.
	static const TPair<FName, const TCHAR*> ArmorPieces[] =
	{
		{ TEXT("upperarm_l"), TEXT("/Game/Characters/SAOMMO/Armor/SM_ShoulderPad_L.SM_ShoulderPad_L") },
		{ TEXT("upperarm_r"), TEXT("/Game/Characters/SAOMMO/Armor/SM_ShoulderPad_R.SM_ShoulderPad_R") },
		{ TEXT("spine_03"), TEXT("/Game/Characters/SAOMMO/Armor/SM_ChestPlate.SM_ChestPlate") },
		{ TEXT("lowerarm_l"), TEXT("/Game/Characters/SAOMMO/Armor/SM_Bracer_L.SM_Bracer_L") },
		{ TEXT("lowerarm_r"), TEXT("/Game/Characters/SAOMMO/Armor/SM_Bracer_R.SM_Bracer_R") },
	};
	UMaterialInterface* ArmorMaterial = Cast<UMaterialInterface>(StaticLoadObject(
		UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Game/World/BuilderKit/Materials/M_SAOMMO_Metal.M_SAOMMO_Metal")));
	if (USkeletalMeshComponent* Skel = GetMesh())
	{
		for (const TPair<FName, const TCHAR*>& Piece : ArmorPieces)
		{
			UStaticMesh* ArmorMesh = Cast<UStaticMesh>(StaticLoadObject(
				UStaticMesh::StaticClass(), nullptr, Piece.Value));
			if (!ArmorMesh)
			{
				UE_LOG(LogGame, Warning, TEXT("SAOMMO armor: missing %s"), Piece.Value);
				continue;
			}
			UStaticMeshComponent* ArmorComp = NewObject<UStaticMeshComponent>(this);
			ArmorComp->SetStaticMesh(ArmorMesh);
			ArmorComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (ArmorMaterial)
			{
				ArmorComp->SetMaterial(0, ArmorMaterial);
			}
			ArmorComp->RegisterComponent();
			ArmorComp->AttachToComponent(Skel,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale, Piece.Key);
			UE_LOG(LogGame, Display, TEXT("SAOMMO armor: attached %s to %s"),
				*ArmorMesh->GetName(), *Piece.Key.ToString());
		}
	}
}

void APlayerCharacter::ApplySwordUpgrade()
{
	if (!EquippedSword)
	{
		// Bare test world / not spawned yet: nothing to derive from. The level
		// stays on the progression component and is applied on the next spawn.
		return;
	}
	EquippedSword->ApplyUpgrade(ProgressionComponent
		? ProgressionComponent->SwordUpgradeLevel
		: 0);
}

void APlayerCharacter::SetCameraMode(ECameraMode NewMode)
{
	if (CameraMode == NewMode)
	{
		return;
	}

	CameraMode = NewMode;
	UpdateCameraAttachment();
}

void APlayerCharacter::UpdateCameraAttachment()
{
	if (!FollowCamera || !CameraBoom)
	{
		return;
	}

	if (CameraMode == ECameraMode::FirstPerson)
	{
		// Runtime attach: SetupAttachment only valid in construction; use AttachToComponent.
		FollowCamera->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		FollowCamera->SetRelativeLocation(FVector(0.0f, 0.0f, FirstPersonEyeHeight));
		FollowCamera->bUsePawnControlRotation = true;
		CameraBoom->bDoCollisionTest = false;
		// Hide our own head/body from our own camera (the sword stays
		// visible: it is a separate owned actor, not part of the mesh).
		// bCastHiddenShadow=false too, or the hidden body still throws a
		// visible FP shadow on the ground. SetCastShadow(false) as well:
		// hidden-shadow flags don't catch every lighting path (VSM/Lumen).
		if (GetMesh())
		{
			GetMesh()->SetOwnerNoSee(true);
			GetMesh()->bCastHiddenShadow = false;
			GetMesh()->SetCastShadow(false);
		}
		if (EquippedSword)
		{
			EquippedSword->SetShadowCasting(false);
		}
	}
	else
	{
		FollowCamera->AttachToComponent(CameraBoom, FAttachmentTransformRules::SnapToTargetNotIncludingScale, USpringArmComponent::SocketName);
		FollowCamera->SetRelativeLocation(FVector::ZeroVector);
		FollowCamera->bUsePawnControlRotation = false;
		CameraBoom->TargetArmLength = ThirdPersonBoomLength;
		CameraBoom->bDoCollisionTest = true;
		if (GetMesh())
		{
			GetMesh()->SetOwnerNoSee(false);
			GetMesh()->bCastHiddenShadow = true;
			GetMesh()->SetCastShadow(true);
		}
		if (EquippedSword)
		{
			EquippedSword->SetShadowCasting(true);
		}
	}
}

void APlayerCharacter::OnMove(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();

	if (GetController())
	{
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		AddMovementInput(ForwardDirection, MovementVector.Y);
		AddMovementInput(RightDirection, MovementVector.X);

		// Movement must not depend on the optional input-frame recorder. A
		// missing/replaced recorder should never make the pawn uncontrollable.
		if (InputFrame)
		{
			InputFrame->CurrentFrame.Move = MovementVector;
		}
	}
}

void APlayerCharacter::OnLook(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (GetController())
	{
		AddControllerYawInput(LookAxisVector.X);
		AddControllerPitchInput(LookAxisVector.Y);

		if (InputFrame)
		{
			InputFrame->CurrentFrame.Turn = LookAxisVector;
		}
	}
}

void APlayerCharacter::OnToggleCamera(const FInputActionValue& Value)
{
	SetCameraMode(CameraMode == ECameraMode::FirstPerson
		? ECameraMode::ThirdPerson
		: ECameraMode::FirstPerson);
}

void APlayerCharacter::OnAttack(const FInputActionValue& Value)
{
	// Open inventory is view-only: swings while reading would hit unseen
	// enemies and waste the attack window (S04-P05 UI focus).
	if (const AMainPlayerController* PC = Cast<AMainPlayerController>(GetController()))
	{
		if (PC->IsInventoryOpen())
		{
			return;
		}
	}
	if (InputFrame)
	{
		InputFrame->CurrentFrame.bAttack = true;
	}
}

void APlayerCharacter::OnInteract(const FInputActionValue& Value)
{
	if (!InteractionComponent)
	{
		return;
	}

	// Standard split (S04-P06 follow-up): the inventory key always toggles the
	// inventory screen, the interact key only touches the focused world target
	// (no-op when nothing is in reach). Both keys share IA_Interact, so the
	// inventory press is detected via key state - the key itself comes from
	// KeybindSettings (ADR-019), so the row is rebindable in the settings menu.
	bool bInventoryKey = false;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		bInventoryKey = PC->WasInputKeyJustPressed(SAOMMOKeybinds::GetKey(TEXT("Inventory")));
		UE_LOG(LogGame, Display, TEXT("SAOMMO input: OnInteract fired, inventory-just-pressed=%d"), bInventoryKey ? 1 : 0);
	}
	HandleInteractKey(bInventoryKey);
}

void APlayerCharacter::HandleInteractKey(bool bInventoryKey)
{
	if (bInventoryKey)
	{
		if (AMainPlayerController* MainPC = Cast<AMainPlayerController>(GetController()))
		{
			MainPC->ToggleInventory();
		}
		return;
	}

	if (InteractionComponent)
	{
		InteractionComponent->Interact();
	}
}

void APlayerCharacter::OnJump(const FInputActionValue& Value)
{
	Jump();
}

float APlayerCharacter::TakeDamage(float Damage, const struct FDamageEvent& DamageEvent,
	class AController* EventInstigator, AActor* DamageCauser)
{
	if (CurrentHealth <= 0.0f || Damage <= 0.0f)
	{
		return 0.0f;
	}

	CurrentHealth = FMath::Max(0.0f, CurrentHealth - Damage);

	if (CurrentHealth <= 0.0f)
	{
		Die();
	}

	return Damage;
}

float APlayerCharacter::Heal(float Amount)
{
	if (Amount <= 0.0f || CurrentHealth <= 0.0f)
	{
		return 0.0f;
	}

	const float Missing = MaxHealth - CurrentHealth;
	const float Applied = FMath::Min(Missing, Amount);
	CurrentHealth += Applied;
	return Applied;
}

void APlayerCharacter::Die()
{
	OnDied.Broadcast();
	// The blade falls to the ground and lingers as physical debris; the
	// respawn path (PlayerController) equips a fresh sword on the new pawn.
	if (EquippedSword)
	{
		EquippedSword->DropPhysics();
		EquippedSword = nullptr;
	}
	Destroy();
}

void APlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
		{
			EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &APlayerCharacter::OnMove);
		}
		if (LookAction)
		{
			EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &APlayerCharacter::OnLook);
		}
		if (ToggleCameraAction)
		{
			EnhancedInput->BindAction(ToggleCameraAction, ETriggerEvent::Started, this, &APlayerCharacter::OnToggleCamera);
		}
		if (AttackAction)
		{
			EnhancedInput->BindAction(AttackAction, ETriggerEvent::Started, this, &APlayerCharacter::OnAttack);
		}
		if (InteractAction)
		{
			EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &APlayerCharacter::OnInteract);
		}
		if (JumpAction)
		{
			EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &APlayerCharacter::OnJump);
		}

		// Sprint: transient action + Shift mapping built in code, so the
		// feature ships with zero InputAction/IMC assets (same guarantee
		// as the code-only HUD).
		EnsureSprintMapping();
		if (SprintAction)
		{
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &APlayerCharacter::OnSprintStarted);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &APlayerCharacter::OnSprintStopped);
			EnhancedInput->BindAction(SprintAction, ETriggerEvent::Canceled, this, &APlayerCharacter::OnSprintStopped);
		}
	}
}

void APlayerCharacter::EnsureSprintMapping()
{
	if (SprintAction && SprintMapping)
	{
		// Already built; still make sure the local player has the mapping
		// (respawn creates a fresh pawn against the same local player).
	}
	else
	{
		SprintAction = NewObject<UInputAction>(this, TEXT("IA_Sprint_Runtime"));
		SprintMapping = NewObject<UInputMappingContext>(this, TEXT("IMC_Sprint_Runtime"));
		if (SprintAction && SprintMapping)
		{
			SprintAction->ValueType = EInputActionValueType::Boolean;
			// Persisted override first (ADR-019); LeftShift is the default.
			SprintMapping->MapKey(SprintAction, SAOMMOKeybinds::GetKey(TEXT("Sprint")));
		}
		else
		{
			SprintAction = nullptr;
			SprintMapping = nullptr;
			return;
		}
	}

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (!Sub->HasMappingContext(SprintMapping))
				{
					Sub->AddMappingContext(SprintMapping, 0);
				}
			}
		}
	}
}

void APlayerCharacter::RefreshSprintKeybind()
{
	SAOMMOKeybinds::ApplyKeyToAction(SprintMapping, SprintAction, TEXT("Sprint"));
}

void APlayerCharacter::OnSprintStarted(const FInputActionValue& Value)
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = SprintSpeed;
	}
}

void APlayerCharacter::OnSprintStopped(const FInputActionValue& Value)
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = WalkSpeed;
	}
}
