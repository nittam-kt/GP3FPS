// Copyright Epic Games, Inc. All Rights Reserved.

#include "GP3FPSCharacter.h"
#include "GP3FPSProjectile.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Engine/LocalPlayer.h"
#include "Net/UnrealNetwork.h"
#include "GP3FPSWeaponComponent.h"
#include "GP3FPSPickUpComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GP3FPSGameMode.h"

DEFINE_LOG_CATEGORY(LogTemplateCharacter);

//////////////////////////////////////////////////////////////////////////
// AGP3FPSCharacter

AGP3FPSCharacter::AGP3FPSCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);
		
	// Create a CameraComponent	
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetCapsuleComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-10.f, 0.f, 60.f)); // Position the camera
	FirstPersonCameraComponent->bUsePawnControlRotation = true;

	// Create a mesh component that will be used when being viewed from a '1st person' view (when controlling this pawn)
	Mesh1P = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("CharacterMesh1P"));
	Mesh1P->SetOnlyOwnerSee(true);
	Mesh1P->SetupAttachment(FirstPersonCameraComponent);
	Mesh1P->bCastDynamicShadow = false;
	Mesh1P->CastShadow = false;
	Mesh1P->SetRelativeLocation(FVector(-30.f, 0.f, -150.f));

}

//////////////////////////////////////////////////////////////////////////// Input

void AGP3FPSCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	// Add Input Mapping Context
	if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
}

void AGP3FPSCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{	
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AGP3FPSCharacter::Move);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AGP3FPSCharacter::Look);
	}
	else
	{
		UE_LOG(LogTemplateCharacter, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}


void AGP3FPSCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		// add movement 
		AddMovementInput(GetActorForwardVector(), MovementVector.Y);
		AddMovementInput(GetActorRightVector(), MovementVector.X);
	}
}

void AGP3FPSCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	if (Controller != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(LookAxisVector.X);
		AddControllerPitchInput(LookAxisVector.Y);
	}
}


void AGP3FPSCharacter::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AGP3FPSCharacter, CurrentWeapon);
}


bool AGP3FPSCharacter::TryClaimWeapon(UGP3FPSWeaponComponent* Weapon)
{
	if(!HasAuthority() || !IsValid(Weapon) || IsValid(CurrentWeapon))
	{
		return false;
	}

	AActor* PickupActor = Weapon->GetOwner();

	// すでに誰かが取得した武器なら拒否する。
	if(Cast<AGP3FPSCharacter>(PickupActor->GetOwner()))
	{
		return false;
	}

	PickupActor->SetOwner(this);
	CurrentWeapon = Weapon;

	// サーバー自身でも装備する。
	OnRep_CurrentWeapon();
	return true;
}


void AGP3FPSCharacter::OnRep_CurrentWeapon()
{
	if(!IsValid(CurrentWeapon))
	{
		return;
	}

	AActor* PickupActor = CurrentWeapon->GetOwner();
	PickupActor->SetOwner(this);
	PickupActor->SetActorEnableCollision(false);

	auto* Pickup =
		PickupActor->FindComponentByClass<UGP3FPSPickUpComponent>();

	if(Pickup)
	{
		// 既存のBlueprintの装備・アニメーション設定を実行する。
		Pickup->OnPickUp.Broadcast(this);
	}
}


void AGP3FPSCharacter::ServerFire_Implementation()
{
	if(IsValid(CurrentWeapon))
	{
		CurrentWeapon->SpawnProjectile();
	}
}


float AGP3FPSCharacter::TakeDamage(
	float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if(!HasAuthority() || DamageAmount <= 0.0f || Health <= 0.0f)
	{
		return 0.0f;
	}

	const float AppliedDamage = FMath::Min(Health, DamageAmount);
	Health -= AppliedDamage;

	FString Message = FString::Printf(TEXT("[Server] %s HP: %.0f"), *GetName(), Health);
	UKismetSystemLibrary::PrintString(this, Message, true, true, FColor::Red, 4.f, TEXT("None"));

	if(Health <= 0.0f)
	{
		Die();
	}
	return AppliedDamage;
}


void AGP3FPSCharacter::OnRep_Health()
{
	FString Message = FString::Printf(TEXT("[Client] %s HP: %.0f"), *GetName(), Health);
	UKismetSystemLibrary::PrintString(this, Message, true, true, FColor::Red, 4.f, TEXT("None"));
}


void AGP3FPSCharacter::Die()
{
	// 古い Pawn との関連を切る前に退避する。
	AController* DeadController = GetController();

	// 武器を出したときに、自分が拾い直さないようにする。
	SetActorEnableCollision(false);

	// 武器を落とす
	if(IsValid(CurrentWeapon))
	{
		DropCurrentWeapon();
	}

	DetachFromControllerPendingDestroy();

	// 同じ Controller でリスポーン
	if(IsValid(DeadController))
	{
		if(auto* GameMode = GetWorld()->GetAuthGameMode<AGP3FPSGameMode>())
		{
			GameMode->ScheduleRespawn(DeadController);
		}
	}

	Destroy();
}


void AGP3FPSCharacter::DropCurrentWeapon()
{
	if(!HasAuthority() || !IsValid(CurrentWeapon))
	{
		return;
	}

	// 武器コンポーネントを持っている BP_PickUp_Rifle の Actor。
	AActor* EquippedActor = CurrentWeapon->GetOwner();
	CurrentWeapon = nullptr;

	if(!IsValid(EquippedActor))
	{
		return;
	}

	// 死亡位置に置く
	const FVector DropLocation = GetActorLocation();
	const FRotator DropRotation(0.0f, GetActorRotation().Yaw, 0.0f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* DroppedActor = GetWorld()->SpawnActor<AActor>(
		EquippedActor->GetClass(), DropLocation, DropRotation, SpawnParams);

	if(!DroppedActor)
	{
		UE_LOG(LogTemp, Warning, TEXT("Failed to spawn dropped weapon"));
	}

	EquippedActor->Destroy();
}
