// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/GazeDetectionComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

UGazeDetectionComponent::UGazeDetectionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UGazeDetectionComponent::BeginPlay()
{
	Super::BeginPlay();

	const AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (OwnerActor && OwnerActor->HasAuthority() && World && bEnableGazeFreeze)
	{
		World->GetTimerManager().SetTimer(
			GazeCheckTimerHandle,
			this,
			&UGazeDetectionComponent::EvaluateGazeOnServer,
			CheckIntervalSeconds,
			true);
	}
}

void UGazeDetectionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GazeCheckTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UGazeDetectionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UGazeDetectionComponent, bIsBeingWatched);
	DOREPLIFETIME(UGazeDetectionComponent, WatcherCount);
}

void UGazeDetectionComponent::EvaluateGazeOnServer()
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (!OwnerActor || !OwnerActor->HasAuthority() || !World)
	{
		return;
	}

	if (!bEnableGazeFreeze)
	{
		SetWatchedStateOnServer(false, 0);
		return;
	}

	if (const AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(OwnerActor))
	{
		if (Ghost->GetCurrentGhostState() == EScrubbyGhostState::Disabled)
		{
			SetWatchedStateOnServer(false, 0);
			return;
		}
	}

	const AScrubbyGhostCharacter* OwnerGhost = Cast<AScrubbyGhostCharacter>(OwnerActor);
	int32 CurrentWatchers = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
		if (!IsValid(PlayerPawn))
		{
			continue;
		}

		if (const UScrubbyDurabilityComponent* DurabilityComp = PlayerPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			if (DurabilityComp->IsSoulDetached())
			{
				continue;
			}
		}

		if (OwnerGhost && !OwnerGhost->BP_CanTargetActor(PlayerPawn))
		{
			continue;
		}

		if (IsPlayerWatchingOwner(PlayerPawn))
		{
			++CurrentWatchers;
		}
	}

	const double CurrentTime = World->GetTimeSeconds();
	if (CurrentWatchers > 0)
	{
		LastWatchedTimeSeconds = CurrentTime;
		SetWatchedStateOnServer(true, CurrentWatchers);
		return;
	}

	if (bIsBeingWatched && LastWatchedTimeSeconds >= 0.0 && (CurrentTime - LastWatchedTimeSeconds) < UnfreezeGraceSeconds)
	{
		WatcherCount = 0;
		return;
	}

	SetWatchedStateOnServer(false, 0);
}

bool UGazeDetectionComponent::IsPlayerWatchingOwner(const APawn* InPlayerPawn) const
{
	const AActor* OwnerActor = GetOwner();
	const UWorld* World = GetWorld();
	if (!OwnerActor || !World || !IsValid(InPlayerPawn))
	{
		return false;
	}

	const FVector EyeLocation = InPlayerPawn->GetPawnViewLocation();
	const FVector EyeForward = InPlayerPawn->GetBaseAimRotation().Vector();

	FVector BoundsOrigin = OwnerActor->GetActorLocation();
	FVector BoundsExtent = FVector::ZeroVector;
	OwnerActor->GetActorBounds(true, BoundsOrigin, BoundsExtent);

	const float MaxDistSq = FMath::Square(MaxGazeDistance);
	if (FVector::DistSquared(EyeLocation, BoundsOrigin) > MaxDistSq)
	{
		return false;
	}

	const float MinDot = FMath::Cos(FMath::DegreesToRadians(PlayerHalfFOVDegrees));
	const FVector ToCenterDir = (BoundsOrigin - EyeLocation).GetSafeNormal();
	if (FVector::DotProduct(EyeForward, ToCenterDir) < MinDot)
	{
		return false;
	}

	// Check chest/center and upper head height so low cover does not cause false unfreezes.
	const FVector TargetPoints[2] = {
		BoundsOrigin,
		BoundsOrigin + FVector(0.0, 0.0, BoundsExtent.Z * 0.6)
	};

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(GhostGazeTrace), false);
	QueryParams.AddIgnoredActor(InPlayerPawn);
	QueryParams.AddIgnoredActor(OwnerActor);

	FHitResult HitResult;
	for (const FVector& Point : TargetPoints)
	{
		if (!World->LineTraceSingleByChannel(HitResult, EyeLocation, Point, GazeTraceChannel, QueryParams))
		{
			return true;
		}
	}

	return false;
}

void UGazeDetectionComponent::SetWatchedStateOnServer(bool bNewWatched, int32 InWatcherCount)
{
	WatcherCount = InWatcherCount;
	if (bIsBeingWatched == bNewWatched)
	{
		return;
	}

	bIsBeingWatched = bNewWatched;
	// Listen server does not automatically trigger OnRep_ on local mutations.
	OnRep_IsBeingWatched();
}

void UGazeDetectionComponent::OnRep_IsBeingWatched()
{
	OnWatchedStateChanged.Broadcast(bIsBeingWatched);

	if (AScrubbyGhostCharacter* Ghost = Cast<AScrubbyGhostCharacter>(GetOwner()))
	{
		Ghost->HandleGazeFreezeChanged(bIsBeingWatched);
	}
}
