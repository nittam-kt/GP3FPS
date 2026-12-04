// Copyright Epic Games, Inc. All Rights Reserved.


#include "GP3FPSWeaponComponent.h"
#include "GP3FPSCharacter.h"
#include "GP3FPSProjectile.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Animation/AnimInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"

// Sets default values for this component's properties
UGP3FPSWeaponComponent::UGP3FPSWeaponComponent()
{
	// Default offset from the character location for projectiles to spawn
	MuzzleOffset = FVector(100.0f, 0.0f, 10.0f);
}


void UGP3FPSWeaponComponent::Fire()
{
	if (Character == nullptr || Character->GetController() == nullptr)
	{
		return;
	}

	// Try and fire a projectile
	if (ProjectileClass != nullptr)
	{
		Character->ServerFire();
	}
	
	// Try and play the sound if specified
	if (FireSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FireSound, Character->GetActorLocation());
	}
	
	// Try and play a firing animation if specified
	if (FireAnimation != nullptr)
	{
		// Get the animation object for the arms mesh
		UAnimInstance* AnimInstance = Character->GetMesh1P()->GetAnimInstance();
		if (AnimInstance != nullptr)
		{
			AnimInstance->Montage_Play(FireAnimation, 1.f);
		}
	}
}

bool UGP3FPSWeaponComponent::AttachWeapon(AGP3FPSCharacter* TargetCharacter)
{
	if(!IsValid(TargetCharacter) || IsValid(Character))
	{
		return false;
	}

	Character = TargetCharacter;

	// Check that the character is valid, and has no weapon component yet
	if(Character == nullptr || Character->GetInstanceComponents().FindItemByClass<UGP3FPSWeaponComponent>())
	{
		return false;
	}

	if(Character->IsLocallyControlled())
	{
		AttachToComponent(
			Character->GetMesh1P(),
			FAttachmentTransformRules::SnapToTargetNotIncludingScale,
			TEXT("GripPoint"));
	}
	else
	{
		// 相手から見た銃は、キャラクター本体に追従させる。
		AttachToComponent(
			Character->GetRootComponent(),
			FAttachmentTransformRules::SnapToTargetNotIncludingScale);

		SetRelativeLocation(FVector(30.f, 30.f, 10.f));
	}

	// Set up action bindings
	APlayerController* PlayerController =
		Cast<APlayerController>(Character->GetController());
	if(PlayerController && PlayerController->IsLocalController())
	{
		if(UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			// Set the priority of the mapping to 1, so that it overrides the Jump action with the Fire action when using touch input
			Subsystem->AddMappingContext(FireMappingContext, 1);
		}

		if(UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent))
		{
			// Fire
			EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Triggered, this, &UGP3FPSWeaponComponent::Fire);
		}
	}

	return true;
}

void UGP3FPSWeaponComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// ensure we have a character owner
	if (Character != nullptr)
	{
		// remove the input mapping context from the Player Controller
		if (APlayerController* PlayerController = Cast<APlayerController>(Character->GetController()))
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
			{
				Subsystem->RemoveMappingContext(FireMappingContext);
			}
		}
	}

	// maintain the EndPlay call chain
	Super::EndPlay(EndPlayReason);
}


void UGP3FPSWeaponComponent::SpawnProjectile()
{
	if(!IsValid(Character) || !Character->HasAuthority() ||
		!Character->GetController() || !ProjectileClass)
	{
		return;
	}

	const FVector ViewLocation =
		Character->GetFirstPersonCameraComponent()->GetComponentLocation();

	const FRotator AimRotation =
		Character->GetControlRotation();

	const FVector SpawnLocation =
		ViewLocation + AimRotation.RotateVector(MuzzleOffset);

	FActorSpawnParameters Params;
	Params.Owner = Character;
	Params.Instigator = Character;
	Params.SpawnCollisionHandlingOverride =
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

	auto* Projectile = GetWorld()->SpawnActor<AGP3FPSProjectile>(
		ProjectileClass,
		SpawnLocation,
		AimRotation,
		Params);

	if(Projectile)
	{
		Projectile->GetCollisionComp()->IgnoreActorWhenMoving(
			Character, true);
	}
}