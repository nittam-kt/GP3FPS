// Copyright Epic Games, Inc. All Rights Reserved.

#include "GP3FPSPickUpComponent.h"
#include "GP3FPSWeaponComponent.h"

UGP3FPSPickUpComponent::UGP3FPSPickUpComponent()
{
	// Setup the Sphere Collision
	SphereRadius = 32.f;
}

void UGP3FPSPickUpComponent::BeginPlay()
{
	Super::BeginPlay();

	// Register our Overlap Event
	OnComponentBeginOverlap.AddDynamic(this, &UGP3FPSPickUpComponent::OnSphereBeginOverlap);
}

void UGP3FPSPickUpComponent::OnSphereBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if(!GetOwner()->HasAuthority())
	{
		return;
	}

	// Checking if it is a First Person Character overlapping
	AGP3FPSCharacter* Character = Cast<AGP3FPSCharacter>(OtherActor);
	auto* Weapon =
		GetOwner()->FindComponentByClass<UGP3FPSWeaponComponent>();

	if(Character != nullptr && Character->TryClaimWeapon(Weapon))
	{
		// Unregister from the Overlap Event so it is no longer triggered
		OnComponentBeginOverlap.RemoveAll(this);
	}
}
