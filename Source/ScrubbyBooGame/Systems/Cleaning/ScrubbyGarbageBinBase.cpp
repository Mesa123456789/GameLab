// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyGarbageBinBase.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "ScrubbyBooGame.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/Grab/ScrubbyGrabRegistrySubsystem.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"

AScrubbyGarbageBinBase::AScrubbyGarbageBinBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(true);
	SetMobility(EComponentMobility::Movable);
	SetNetUpdateFrequency(60.0f);
	SetMinNetUpdateFrequency(10.0f);
}

void AScrubbyGarbageBinBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyGarbageBinBase, ActiveDragHandCount);
	DOREPLIFETIME(AScrubbyGarbageBinBase, CollectedGarbageCount);
}

void AScrubbyGarbageBinBase::BeginPlay()
{
	Super::BeginPlay();

	static const FName GrabAssistName(TEXT("GrabAssistCollision"));
	for (UActorComponent* Comp : GetComponents())
	{
		UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
		if (!IsValid(Prim))
		{
			continue;
		}

		if (Prim->GetFName() == GrabAssistName)
		{
			Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Prim->SetGenerateOverlapEvents(false);
			continue;
		}

		// Auto-bind CollectTrigger if Blueprint did not explicitly call RegisterCollectionZone in Event BeginPlay.
		if (!CollectionZoneComponent.IsValid() && !AutoCollectionZoneComponentName.IsNone() && Prim->GetFName() == AutoCollectionZoneComponentName)
		{
			RegisterCollectionZone(Prim);
		}
	}

	if (ActiveDragHandCount > 0)
	{
		ApplyDragPawnCollisionState();
	}
}

void AScrubbyGarbageBinBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindCollectionZone();
	PendingGarbageActors.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PendingGarbageTimerHandle);
		World->GetTimerManager().ClearTimer(PawnCollisionRestoreTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyGarbageBinBase::RegisterCollectionZone(UPrimitiveComponent* InCollectionZone)
{
	if (CollectionZoneComponent.Get() == InCollectionZone)
	{
		return;
	}

	UnbindCollectionZone();
	CollectionZoneComponent = InCollectionZone;

	if (IsValid(InCollectionZone))
	{
		InCollectionZone->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		InCollectionZone->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}

	if (HasAuthority() && IsValid(InCollectionZone))
	{
		InCollectionZone->OnComponentBeginOverlap.AddUniqueDynamic(this, &AScrubbyGarbageBinBase::HandleCollectionZoneBeginOverlap);
		InCollectionZone->OnComponentEndOverlap.AddUniqueDynamic(this, &AScrubbyGarbageBinBase::HandleCollectionZoneEndOverlap);
	}
}

bool AScrubbyGarbageBinBase::ServerCollectGarbageActor(AActor* CandidateActor, APawn* InstigatorPawn)
{
	if (!HasAuthority() || !IsValid(CandidateActor) || CandidateActor == this)
	{
		return false;
	}

	UScrubbyCleanableComponent* Cleanable = CandidateActor->FindComponentByClass<UScrubbyCleanableComponent>();
	if (!Cleanable || Cleanable->IsCompleted() || Cleanable->GetDirtType() != EScrubbyDirtType::Garbage)
	{
		return false;
	}

	// Release any player gripping this garbage BEFORE disabling collision/physics in CompleteCollection.
	APawn* EffectiveInstigator = InstigatorPawn;
	if (UWorld* World = GetWorld())
	{
		if (UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>())
		{
			TArray<APawn*> Holders;
			Registry->GetHoldersForActor(CandidateActor, Holders);
			for (APawn* HolderPawn : Holders)
			{
				if (IsValid(HolderPawn))
				{
					if (!EffectiveInstigator)
					{
						EffectiveInstigator = HolderPawn;
					}
					if (UScrubbyGrabSyncComponent* GrabSync = HolderPawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
					{
						GrabSync->ForceReleaseActor(CandidateActor);
					}
				}
			}
		}
	}

	if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		ProgressComp->RegisterCleanable(Cleanable);
	}

	if (!Cleanable->CompleteCollection(EffectiveInstigator))
	{
		return false;
	}

	PendingGarbageActors.Remove(CandidateActor);
	RefreshPendingGarbageTimer();

	++CollectedGarbageCount;
	UE_LOG(LogScrubbyBooGame, Log, TEXT("[GarbageBin] %s collected '%s' (Instigator=%s, BinCount=%d)."),
		*GetName(), *GetNameSafe(CandidateActor), *GetNameSafe(EffectiveInstigator), CollectedGarbageCount);
	OnRep_CollectedGarbageCount();
	return true;
}

bool AScrubbyGarbageBinBase::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::PhysicsDrag;
	return IsValid(GrabberPawn);
}

bool AScrubbyGarbageBinBase::AllowsMultiPlayerGrab_Implementation() const
{
	return bAllowMultiPlayerDrag;
}

void AScrubbyGarbageBinBase::OnServerGrabbed_Implementation(APawn* /*GrabberPawn*/, EScrubbyHandSide /*Hand*/, int32 TotalHandsOnActor)
{
	if (!HasAuthority())
	{
		return;
	}

	const int32 NewCount = FMath::Max(1, TotalHandsOnActor);
	if (ActiveDragHandCount != NewCount)
	{
		ActiveDragHandCount = NewCount;
		OnRep_ActiveDragHandCount();
	}
}

void AScrubbyGarbageBinBase::OnServerReleased_Implementation(APawn* /*PreviousGrabberPawn*/, EScrubbyHandSide /*Hand*/, int32 RemainingHandsOnActor)
{
	if (!HasAuthority())
	{
		return;
	}

	const int32 NewCount = FMath::Max(0, RemainingHandsOnActor);
	if (ActiveDragHandCount != NewCount)
	{
		ActiveDragHandCount = NewCount;
		OnRep_ActiveDragHandCount();
	}
}

void AScrubbyGarbageBinBase::OnServerScrubInputChanged_Implementation(APawn* /*HolderPawn*/, bool /*bScrubHeld*/)
{
}

void AScrubbyGarbageBinBase::OnRep_ActiveDragHandCount()
{
	ApplyDragPawnCollisionState();

	const bool bIsDragged = ActiveDragHandCount > 0;
	OnDragStateChanged.Broadcast(bIsDragged, ActiveDragHandCount);
	BP_OnDragStateChanged(bIsDragged, ActiveDragHandCount);
}

void AScrubbyGarbageBinBase::OnRep_CollectedGarbageCount()
{
	OnGarbageCollected.Broadcast(CollectedGarbageCount);
	BP_OnGarbageCollected(CollectedGarbageCount);
}

void AScrubbyGarbageBinBase::HandleCollectionZoneBeginOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/,
	bool /*bFromSweep*/,
	const FHitResult& /*SweepResult*/)
{
	if (!HasAuthority() || !IsValid(OtherActor) || OtherActor == this)
	{
		return;
	}

	UScrubbyCleanableComponent* Cleanable = OtherActor->FindComponentByClass<UScrubbyCleanableComponent>();
	if (!Cleanable || Cleanable->IsCompleted() || Cleanable->GetDirtType() != EScrubbyDirtType::Garbage)
	{
		return;
	}

	if (bCollectWhileHeld || !IsActorCurrentlyHeld(OtherActor))
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("[GarbageBin] %s CollectTrigger overlapped '%s' -> collecting immediately."),
			*GetName(), *GetNameSafe(OtherActor));
		ServerCollectGarbageActor(OtherActor, nullptr);
	}
	else
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("[GarbageBin] %s CollectTrigger overlapped '%s' while held -> queued pending release."),
			*GetName(), *GetNameSafe(OtherActor));
		PendingGarbageActors.Add(OtherActor);
		RefreshPendingGarbageTimer();
	}
}

void AScrubbyGarbageBinBase::HandleCollectionZoneEndOverlap(
	UPrimitiveComponent* /*OverlappedComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	int32 /*OtherBodyIndex*/)
{
	if (!HasAuthority() || !OtherActor)
	{
		return;
	}

	if (PendingGarbageActors.Remove(OtherActor) > 0)
	{
		RefreshPendingGarbageTimer();
	}
}

void AScrubbyGarbageBinBase::UnbindCollectionZone()
{
	if (UPrimitiveComponent* OldZone = CollectionZoneComponent.Get())
	{
		OldZone->OnComponentBeginOverlap.RemoveDynamic(this, &AScrubbyGarbageBinBase::HandleCollectionZoneBeginOverlap);
		OldZone->OnComponentEndOverlap.RemoveDynamic(this, &AScrubbyGarbageBinBase::HandleCollectionZoneEndOverlap);
	}
	CollectionZoneComponent.Reset();
}

void AScrubbyGarbageBinBase::RefreshPendingGarbageTimer()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	if (PendingGarbageActors.IsEmpty())
	{
		World->GetTimerManager().ClearTimer(PendingGarbageTimerHandle);
	}
	else if (!World->GetTimerManager().IsTimerActive(PendingGarbageTimerHandle))
	{
		World->GetTimerManager().SetTimer(
			PendingGarbageTimerHandle,
			this,
			&AScrubbyGarbageBinBase::CheckPendingGarbageActors,
			FMath::Max(PendingGarbageCheckInterval, 0.05f),
			true);
	}
}

void AScrubbyGarbageBinBase::CheckPendingGarbageActors()
{
	if (!HasAuthority())
	{
		return;
	}

	TArray<AActor*> ReadyToCollect;
	for (auto It = PendingGarbageActors.CreateIterator(); It; ++It)
	{
		AActor* Candidate = It->Get();
		if (!IsValid(Candidate))
		{
			It.RemoveCurrent();
			continue;
		}

		const UScrubbyCleanableComponent* Cleanable = Candidate->FindComponentByClass<UScrubbyCleanableComponent>();
		if (!Cleanable || Cleanable->IsCompleted() || Cleanable->GetDirtType() != EScrubbyDirtType::Garbage)
		{
			It.RemoveCurrent();
			continue;
		}

		if (bCollectWhileHeld || !IsActorCurrentlyHeld(Candidate))
		{
			ReadyToCollect.Add(Candidate);
		}
	}

	for (AActor* GarbageActor : ReadyToCollect)
	{
		ServerCollectGarbageActor(GarbageActor, nullptr);
	}

	RefreshPendingGarbageTimer();
}

bool AScrubbyGarbageBinBase::IsActorCurrentlyHeld(AActor* CandidateActor) const
{
	if (!IsValid(CandidateActor))
	{
		return false;
	}

	if (CandidateActor->GetAttachParentActor() != nullptr)
	{
		return true;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>())
		{
			return Registry->GetTotalHoldCount(CandidateActor) > 0;
		}
	}

	return false;
}

void AScrubbyGarbageBinBase::ApplyDragPawnCollisionState()
{
	if (!bIgnorePawnCollisionWhileDragged)
	{
		return;
	}

	UStaticMeshComponent* MeshComp = GetStaticMeshComponent();
	if (!IsValid(MeshComp))
	{
		return;
	}

	if (ActiveDragHandCount > 0)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(PawnCollisionRestoreTimerHandle);
		}

		if (!bSavedPawnCollisionResponse)
		{
			SavedPawnCollisionResponse = MeshComp->GetCollisionResponseToChannel(ECC_Pawn);
			bSavedPawnCollisionResponse = true;
		}
		MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	else if (bSavedPawnCollisionResponse)
	{
		TryRestorePawnCollision();
	}
}

bool AScrubbyGarbageBinBase::IsOverlappingAnyPawn() const
{
	UWorld* World = GetWorld();
	const UStaticMeshComponent* MeshComp = GetStaticMeshComponent();
	if (!World || !IsValid(MeshComp))
	{
		return false;
	}

	const FVector BoxCenter = MeshComp->Bounds.Origin;
	const FVector BoxExtent = (MeshComp->Bounds.BoxExtent + FVector(6.0f)).ComponentMax(FVector(10.0f));

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyBinPawnOverlapCheck), false);
	QueryParams.AddIgnoredActor(this);

	return World->OverlapAnyTestByObjectType(
		BoxCenter,
		FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeBox(BoxExtent),
		QueryParams);
}

void AScrubbyGarbageBinBase::TryRestorePawnCollision()
{
	UWorld* World = GetWorld();
	UStaticMeshComponent* MeshComp = GetStaticMeshComponent();
	if (!World || !IsValid(MeshComp) || !bSavedPawnCollisionResponse || ActiveDragHandCount > 0)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(PawnCollisionRestoreTimerHandle);
		}
		return;
	}

	if (!IsOverlappingAnyPawn())
	{
		MeshComp->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnCollisionResponse);
		bSavedPawnCollisionResponse = false;
		World->GetTimerManager().ClearTimer(PawnCollisionRestoreTimerHandle);
		return;
	}

	if (!World->GetTimerManager().IsTimerActive(PawnCollisionRestoreTimerHandle))
	{
		World->GetTimerManager().SetTimer(
			PawnCollisionRestoreTimerHandle,
			this,
			&AScrubbyGarbageBinBase::TryRestorePawnCollision,
			FMath::Max(PawnCollisionRestoreCheckInterval, 0.05f),
			true);
	}
}
