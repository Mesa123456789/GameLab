// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyRitualItemBase.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/VoiceCasting/Data/VoiceSpellDefinitionDataAsset.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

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

void AScrubbyRitualItemBase::OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, int32 /*TotalHandsOnActor*/)
{
	if (!HasAuthority() || !IsValid(GrabberPawn) || !RevivalSpellDefinition)
	{
		return;
	}

	if (UVoiceCastingComponent* VoiceCast = GrabberPawn->FindComponentByClass<UVoiceCastingComponent>())
	{
		VoiceCast->RegisterAuxiliarySpellDefinition(RevivalSpellDefinition);
	}
}

void AScrubbyRitualItemBase::ServerNotifyRevivalCompleted(APawn* ReviverPawn, APawn* RevivedPawn)
{
	if (!HasAuthority())
	{
		return;
	}

	BP_OnRevivalCompleted(ReviverPawn, RevivedPawn);

	if (bConsumeOnRevive)
	{
		if (IsValid(ReviverPawn))
		{
			if (UScrubbyGrabSyncComponent* GrabSync = ReviverPawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
			{
				GrabSync->ForceReleaseActor(this);
			}
		}

		Destroy();
	}
}
