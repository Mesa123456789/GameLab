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
		GrabSyncComponent->OnHeldItemImpact.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleHeldItemImpact);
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

void AScrubbyPlayerBase::HandleHeldItemImpact(const FScrubbySwingImpactInfo& ImpactInfo)
{
	BP_OnHeldItemImpact(ImpactInfo);
}

bool AScrubbyPlayerBase::OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo)
{
	if (!HasAuthority() || ImpactInfo.InstigatorPawn == this)
	{
		return false;
	}

	FVector KnockbackDir = ImpactInfo.SwingVelocity;
	KnockbackDir.Z = 0.0f;
	if (KnockbackDir.IsNearlyZero() && IsValid(ImpactInfo.InstigatorPawn))
	{
		KnockbackDir = GetActorLocation() - ImpactInfo.InstigatorPawn->GetActorLocation();
		KnockbackDir.Z = 0.0f;
	}

	if (KnockbackDir.IsNearlyZero())
	{
		KnockbackDir = -GetActorForwardVector();
		KnockbackDir.Z = 0.0f;
	}
	KnockbackDir.Normalize();

	const float Alpha = FMath::Clamp(ImpactInfo.SwingSpeed / FMath::Max(AllyBonkReferenceMaxSwingSpeed, 1.0f), 0.0f, 1.0f);
	const float KnockbackHoriz = FMath::Lerp(AllyBonkMinKnockbackSpeed, AllyBonkMaxKnockbackSpeed, Alpha);
	const FVector LaunchVel = (KnockbackDir * KnockbackHoriz) + FVector(0.0f, 0.0f, AllyBonkUpwardHopSpeed);

	LaunchCharacter(LaunchVel, false, false);
	Multicast_PlayToolBonkFeedback(ImpactInfo.ImpactLocation, KnockbackDir, ImpactInfo.SwingSpeed);
	return true;
}

void AScrubbyPlayerBase::Multicast_PlayToolBonkFeedback_Implementation(FVector_NetQuantize10 ImpactLocation, FVector_NetQuantize10 BonkDirection, float SwingSpeed)
{
	const FVector Dir(BonkDirection);
	if (PlayerPhysicsComponent)
	{
		const float WhiplashSpeed = FMath::Clamp(SwingSpeed * AllyBonkWhiplashVelocityScale, 140.0f, 340.0f);
		PlayerPhysicsComponent->ApplyUpperBodyBonkImpulse(Dir * WhiplashSpeed);
	}

	BP_OnBonkedByTool(FVector(ImpactLocation), Dir, SwingSpeed);
}
