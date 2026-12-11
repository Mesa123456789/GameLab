// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyRitualItemBase.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"

AScrubbyRitualItemBase::AScrubbyRitualItemBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(60.0f);
	SetMinNetUpdateFrequency(10.0f);

	ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ItemMesh"));
	SetRootComponent(ItemMesh);
	ItemMesh->SetSimulatePhysics(true);
}

bool AScrubbyRitualItemBase::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::GenericCameraHold;
	return IsValid(GrabberPawn);
}
