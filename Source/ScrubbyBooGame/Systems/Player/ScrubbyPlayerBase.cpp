// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Player/ScrubbyPlayerBase.h"

#include "GameFramework/PlayerController.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Player/ScrubbyPlayerPhysicsComponent.h"

AScrubbyPlayerBase::AScrubbyPlayerBase()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(66.0f);
	SetMinNetUpdateFrequency(10.0f);

	GrabSyncComponent = CreateDefaultSubobject<UScrubbyGrabSyncComponent>(TEXT("GrabSyncComponent"));
	PlayerPhysicsComponent = CreateDefaultSubobject<UScrubbyPlayerPhysicsComponent>(TEXT("PlayerPhysicsComponent"));
}

void AScrubbyPlayerBase::BeginPlay()
{
	if (GrabSyncComponent)
	{
		GrabSyncComponent->OnLocalPlayerReady.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleLocalPlayerReady);
		GrabSyncComponent->OnHandStateChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleHandStateChanged);
		GrabSyncComponent->OnScrubbingChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleScrubbingChanged);
		GrabSyncComponent->OnGrabRejected.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleGrabRejected);
	}

	Super::BeginPlay();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
		if (GrabSyncComponent->IsLocalSetupReady() && !bHasFiredLocalPlayerReady)
		{
			TryDispatchLocalPlayerReady(Cast<APlayerController>(GetController()));
		}
	}
}

void AScrubbyPlayerBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::UnPossessed()
{
	if (HasAuthority() && bDropAllOnUnpossess && GrabSyncComponent)
	{
		GrabSyncComponent->ForceDropAll();
	}

	Super::UnPossessed();
}

void AScrubbyPlayerBase::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::OnRep_Controller()
{
	Super::OnRep_Controller();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::TryDispatchLocalPlayerReady(APlayerController* LocalController)
{
	if (bHasFiredLocalPlayerReady || !HasActorBegunPlay() || !IsValid(LocalController) || !IsLocallyControlled())
	{
		return;
	}

	bHasFiredLocalPlayerReady = true;
	BP_OnLocalPlayerReady(LocalController);
}

void AScrubbyPlayerBase::HandleLocalPlayerReady(APlayerController* LocalController)
{
	TryDispatchLocalPlayerReady(LocalController);
}

void AScrubbyPlayerBase::HandleHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState)
{
	BP_OnHandStateChanged(Hand, NewState);
}

void AScrubbyPlayerBase::HandleScrubbingChanged(bool bNewScrubbing)
{
	BP_OnScrubbingChanged(bNewScrubbing);
}

void AScrubbyPlayerBase::HandleGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason)
{
	BP_OnGrabRejected(Hand, TargetActor, Reason);
}
