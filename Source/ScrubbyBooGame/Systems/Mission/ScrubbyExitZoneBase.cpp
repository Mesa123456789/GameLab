// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Mission/ScrubbyExitZoneBase.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Mission/ScrubbyMissionGameMode.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Progression/ScrubbyLoadoutItemTagComponent.h"

AScrubbyExitZoneBase::AScrubbyExitZoneBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	bAlwaysRelevant = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	ExitTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("ExitTrigger"));
	ExitTrigger->SetupAttachment(RootScene);
	ExitTrigger->SetBoxExtent(FVector(150.0f, 150.0f, 130.0f));
	ExitTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExitTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	ExitTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ExitTrigger->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	ExitTrigger->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap);
	ExitTrigger->SetGenerateOverlapEvents(true);
}

void AScrubbyExitZoneBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyExitZoneBase, bExitUnlocked);
}

void AScrubbyExitZoneBase::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		if (ExitTrigger)
		{
			ExitTrigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &AScrubbyExitZoneBase::HandleExitTriggerBeginOverlap);
			ExitTrigger->OnComponentEndOverlap.AddUniqueDynamic(this, &AScrubbyExitZoneBase::HandleExitTriggerEndOverlap);
		}

		if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
		{
			ProgressComp->OnCleaningProgressUpdated.AddUniqueDynamic(this, &AScrubbyExitZoneBase::HandleCleaningProgressUpdated);
			const bool bInitialCompleted = ProgressComp->GetCleaningProgress().bAllCompleted;
			if (bExitUnlocked != bInitialCompleted)
			{
				bExitUnlocked = bInitialCompleted;
				OnRep_ExitUnlocked();
			}
		}
	}
}

void AScrubbyExitZoneBase::ServerRequestEarlyAbort()
{
	if (!HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (AScrubbyMissionGameMode* MissionGM = World->GetAuthGameMode<AScrubbyMissionGameMode>())
		{
			MissionGM->ServerAbortMission();
		}
	}
}

int32 AScrubbyExitZoneBase::GetAlivePlayersInZoneCount() const
{
	int32 AliveCount = 0;
	for (const TWeakObjectPtr<APawn>& WeakPawn : OverlappingPawns)
	{
		const APawn* Pawn = WeakPawn.Get();
		if (!IsValid(Pawn) || !Pawn->IsPlayerControlled())
		{
			continue;
		}

		if (const UScrubbyDurabilityComponent* DurabilityComp = Pawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			if (DurabilityComp->IsSoulDetached())
			{
				continue;
			}
		}

		++AliveCount;
	}

	return AliveCount;
}

void AScrubbyExitZoneBase::CollectExtractedPurchasedItems(TArray<UScrubbyLoadoutItemTagComponent*>& OutExtractedTags) const
{
	if (!HasAuthority() || !ExitTrigger)
	{
		return;
	}

	TSet<const AActor*> SeenActors;

	auto TryCollectActor = [&SeenActors, &OutExtractedTags](AActor* Candidate)
	{
		if (!IsValid(Candidate) || SeenActors.Contains(Candidate))
		{
			return;
		}
		if (UScrubbyLoadoutItemTagComponent* TagComp = Candidate->FindComponentByClass<UScrubbyLoadoutItemTagComponent>())
		{
			if (TagComp->IsPurchasedLoadoutItem())
			{
				SeenActors.Add(Candidate);
				OutExtractedTags.Add(TagComp);
			}
		}
	};

	// 1. Physical items dropped or placed inside the exit volume.
	TArray<AActor*> OverlappingActors;
	ExitTrigger->GetOverlappingActors(OverlappingActors);
	for (AActor* OverlapActor : OverlappingActors)
	{
		TryCollectActor(OverlapActor);
	}

	// 2. Physical items currently held in Left or Right hands of alive players inside the exit zone.
	for (const TWeakObjectPtr<APawn>& WeakPawn : OverlappingPawns)
	{
		const APawn* Pawn = WeakPawn.Get();
		if (!IsValid(Pawn) || !Pawn->IsPlayerControlled())
		{
			continue;
		}
		if (const UScrubbyDurabilityComponent* DurabilityComp = Pawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			if (DurabilityComp->IsSoulDetached())
			{
				continue;
			}
		}
		if (const UScrubbyGrabSyncComponent* GrabComp = Pawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
		{
			TryCollectActor(GrabComp->GetHandState(EScrubbyHandSide::Left).HeldActor);
			TryCollectActor(GrabComp->GetHandState(EScrubbyHandSide::Right).HeldActor);
		}
	}
}

void AScrubbyExitZoneBase::OnRep_ExitUnlocked()
{
	OnExitUnlockedChanged.Broadcast(bExitUnlocked);
	BP_OnExitUnlockedChanged(bExitUnlocked);
}

void AScrubbyExitZoneBase::HandleExitTriggerBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/,
	const FHitResult& /*SweepResult*/)
{
	if (!HasAuthority())
	{
		return;
	}

	APawn* Pawn = Cast<APawn>(OtherActor);
	if (!IsValid(Pawn) || !Pawn->IsPlayerControlled())
	{
		return;
	}

	OverlappingPawns.Add(Pawn);
	if (UScrubbyDurabilityComponent* DurabilityComp = Pawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		DurabilityComp->OnSoulDetachedChanged.AddUniqueDynamic(this, &AScrubbyExitZoneBase::HandlePlayerSoulDetachedChanged);
	}

	RefreshExitOccupancyOnServer();
}

void AScrubbyExitZoneBase::HandleExitTriggerEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/)
{
	if (!HasAuthority())
	{
		return;
	}

	APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn)
	{
		return;
	}

	OverlappingPawns.Remove(Pawn);
	RefreshExitOccupancyOnServer();
}

void AScrubbyExitZoneBase::HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress)
{
	if (!HasAuthority())
	{
		return;
	}

	if (bExitUnlocked != Progress.bAllCompleted)
	{
		bExitUnlocked = Progress.bAllCompleted;
		OnRep_ExitUnlocked();
	}
}

void AScrubbyExitZoneBase::HandlePlayerSoulDetachedChanged(bool /*bNewSoulDetached*/)
{
	if (HasAuthority())
	{
		RefreshExitOccupancyOnServer();
	}
}

void AScrubbyExitZoneBase::RefreshExitOccupancyOnServer()
{
	if (!HasAuthority())
	{
		return;
	}

	for (auto It = OverlappingPawns.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}

	const int32 AliveInZone = GetAlivePlayersInZoneCount();
	OnExitZoneOccupancyChanged.Broadcast(AliveInZone);

	if (UWorld* World = GetWorld())
	{
		if (AScrubbyMissionGameMode* MissionGM = World->GetAuthGameMode<AScrubbyMissionGameMode>())
		{
			MissionGM->ServerNotifyExitZonePlayersChanged(AliveInZone);
		}
	}
}
