// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Hazards/ScrubbyWetFloorHazardBase.h"

#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"

AScrubbyWetFloorHazardBase::AScrubbyWetFloorHazardBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	SlipTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("SlipTrigger"));
	SlipTrigger->SetupAttachment(RootScene);
	SlipTrigger->SetBoxExtent(FVector(90.0f, 90.0f, 25.0f));
	SlipTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SlipTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	SlipTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SlipTrigger->SetGenerateOverlapEvents(true);
}

void AScrubbyWetFloorHazardBase::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && SlipTrigger)
	{
		SlipTrigger->OnComponentBeginOverlap.AddUniqueDynamic(this, &AScrubbyWetFloorHazardBase::HandleSlipBeginOverlap);
	}
}

void AScrubbyWetFloorHazardBase::Multicast_OnPlayerSlipped_Implementation(AActor* SlippedPawn)
{
	OnPlayerSlipped.Broadcast(SlippedPawn);
	BP_OnPlayerSlipped(SlippedPawn);
}

void AScrubbyWetFloorHazardBase::HandleSlipBeginOverlap(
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

	AScrubbyPlayerBase* Player = Cast<AScrubbyPlayerBase>(OtherActor);
	if (!IsValid(Player) || Player->IsRagdolled() || Player->IsRecoveringFromRagdoll() || Player->IsRagdollImmune())
	{
		return;
	}

	if (const UScrubbyDurabilityComponent* DurabilityComp = Player->GetDurabilityComponent())
	{
		if (DurabilityComp->IsSoulDetached())
		{
			return;
		}
	}

	const FVector Velocity2D(Player->GetVelocity().X, Player->GetVelocity().Y, 0.0f);
	if (Velocity2D.Size() < MinSlipSpeed)
	{
		return;
	}

	const FVector SlipDir = Velocity2D.GetSafeNormal();
	const float EffectiveSlideSpeed = FMath::Max(SlipForwardImpulse, Velocity2D.Size() * 1.15f);
	if (Player->ServerEnterSlipRagdoll(SlipDir, EffectiveSlideSpeed, SlipRagdollDuration))
	{
		Multicast_OnPlayerSlipped(Player);
	}
}
