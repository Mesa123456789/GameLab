// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleanableBase.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"

AScrubbyCleanableBase::AScrubbyCleanableBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(false);

	CleanableComponent = CreateDefaultSubobject<UScrubbyCleanableComponent>(TEXT("CleanableComponent"));
}

void AScrubbyCleanableBase::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (bAutoReplicateMovementForGarbage && CleanableComponent && CleanableComponent->GetDirtType() == EScrubbyDirtType::Garbage)
	{
		SetMobility(EComponentMobility::Movable);
		SetReplicateMovement(true);
		SetNetUpdateFrequency(60.0f);
		SetMinNetUpdateFrequency(10.0f);
	}
}

void AScrubbyCleanableBase::BeginPlay()
{
	if (CleanableComponent)
	{
		CleanableComponent->OnProgressChanged.AddUniqueDynamic(this, &AScrubbyCleanableBase::HandleProgressChanged);
		CleanableComponent->OnCompleted.AddUniqueDynamic(this, &AScrubbyCleanableBase::HandleCompleted);
	}

	Super::BeginPlay();

	static const FName GrabAssistName(TEXT("GrabAssistCollision"));
	for (UActorComponent* Comp : GetComponents())
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
		{
			if (Prim->GetFName() == GrabAssistName)
			{
				Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Prim->SetGenerateOverlapEvents(false);
			}
		}
	}
}

bool AScrubbyCleanableBase::ApplyServerCleaningProgress(float DeltaProgress, APawn* InstigatorPawn)
{
	return CleanableComponent ? CleanableComponent->AddCleaningProgress(DeltaProgress, InstigatorPawn) : false;
}

bool AScrubbyCleanableBase::CompleteServerCollection(APawn* InstigatorPawn)
{
	return CleanableComponent ? CleanableComponent->CompleteCollection(InstigatorPawn) : false;
}

void AScrubbyCleanableBase::HandleProgressChanged(float NewProgress)
{
	BP_OnCleanableProgressChanged(NewProgress);
}

void AScrubbyCleanableBase::HandleCompleted(AActor* /*CleanableActor*/, EScrubbyDirtType CompletedDirtType)
{
	BP_OnCleanableCompleted(CompletedDirtType);
}
