// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Hazards/ScrubbyBreakableCollectibleBase.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyNoblemanBehaviorComponent.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"

AScrubbyBreakableCollectibleBase::AScrubbyBreakableCollectibleBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(true);

	CollectibleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CollectibleMesh"));
	SetRootComponent(CollectibleMesh);
	CollectibleMesh->SetSimulatePhysics(true);
	CollectibleMesh->SetNotifyRigidBodyCollision(true);
}

void AScrubbyBreakableCollectibleBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyBreakableCollectibleBase, bIsBroken);
}

void AScrubbyBreakableCollectibleBase::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && CollectibleMesh)
	{
		CollectibleMesh->OnComponentHit.AddUniqueDynamic(this, &AScrubbyBreakableCollectibleBase::HandleMeshHit);
	}
}

bool AScrubbyBreakableCollectibleBase::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::GenericCameraHold;
	return !bIsBroken && IsValid(GrabberPawn);
}

bool AScrubbyBreakableCollectibleBase::OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo)
{
	if (!HasAuthority() || bIsBroken)
	{
		return false;
	}

	if (ImpactInfo.SwingSpeed >= BreakImpactSpeedThreshold * 0.75f)
	{
		return ServerBreakCollectible(ImpactInfo.InstigatorPawn);
	}

	return false;
}

bool AScrubbyBreakableCollectibleBase::ServerBreakCollectible(AActor* InstigatorActor)
{
	if (!HasAuthority() || bIsBroken)
	{
		return false;
	}

	bIsBroken = true;
	OnRep_IsBroken();

	const FVector BreakLoc = GetActorLocation();
	AScrubbyGhostCharacter::ReportGhostNoise(this, BreakLoc, BreakNoiseLoudness, InstigatorActor, 0.0f);
	UScrubbyNoblemanBehaviorComponent::ReportBreakableCollectible(this, BreakLoc, InstigatorActor);

	if (DebrisCleanableClass)
	{
		if (UWorld* World = GetWorld())
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			if (AActor* DebrisActor = World->SpawnActor<AActor>(DebrisCleanableClass, BreakLoc, FRotator::ZeroRotator, SpawnParams))
			{
				if (UScrubbyCleanableComponent* Cleanable = DebrisActor->FindComponentByClass<UScrubbyCleanableComponent>())
				{
					if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
					{
						if (!ProgressComp->TryRegisterDynamicRedirtyCleanable(Cleanable))
						{
							DebrisActor->Destroy();
						}
					}
				}
			}
		}
	}

	OnCollectibleBroken.Broadcast(InstigatorActor);
	return true;
}

void AScrubbyBreakableCollectibleBase::OnRep_IsBroken()
{
	if (bIsBroken && CollectibleMesh)
	{
		CollectibleMesh->SetSimulatePhysics(false);
		CollectibleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CollectibleMesh->SetHiddenInGame(true);
	}

	BP_OnBroken();
}

void AScrubbyBreakableCollectibleBase::HandleMeshHit(
	UPrimitiveComponent* /*HitComponent*/,
	AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/,
	FVector /*NormalImpulse*/,
	const FHitResult& /*Hit*/)
{
	if (!HasAuthority() || bIsBroken || !CollectibleMesh)
	{
		return;
	}

	const float RelSpeed = CollectibleMesh->GetComponentVelocity().Size();
	if (RelSpeed >= BreakImpactSpeedThreshold)
	{
		ServerBreakCollectible(OtherActor);
	}
}
