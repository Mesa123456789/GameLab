// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleaningToolBase.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Systems/Cleaning/ScrubbyCleaningToolComponent.h"

AScrubbyCleaningToolBase::AScrubbyCleaningToolBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	SetReplicateMovement(true);
	SetMobility(EComponentMobility::Movable);
	SetNetUpdateFrequency(60.0f);
	SetMinNetUpdateFrequency(10.0f);

	CleaningToolComponent = CreateDefaultSubobject<UScrubbyCleaningToolComponent>(TEXT("CleaningToolComponent"));
}

void AScrubbyCleaningToolBase::BeginPlay()
{
	if (CleaningToolComponent)
	{
		CleaningToolComponent->OnHolderChanged.AddUniqueDynamic(this, &AScrubbyCleaningToolBase::HandleToolHolderChanged);
		CleaningToolComponent->OnCleaningActiveChanged.AddUniqueDynamic(this, &AScrubbyCleaningToolBase::HandleToolCleaningActiveChanged);
		CleaningToolComponent->OnScrubTickApplied.AddUniqueDynamic(this, &AScrubbyCleaningToolBase::HandleToolScrubTickApplied);
	}

	Super::BeginPlay();

	// Auto-register HeadCleanZone if Blueprint did not already register a custom component in Event BeginPlay.
	if (CleaningToolComponent && !CleaningToolComponent->HasCleanZone() && !AutoCleanZoneComponentName.IsNone())
	{
		for (UActorComponent* Comp : GetComponents())
		{
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
			{
				if (Prim->GetFName() == AutoCleanZoneComponentName)
				{
					CleaningToolComponent->RegisterCleanZone(Prim);
					break;
				}
			}
		}
	}

	if (bIgnorePawnCollision)
	{
		static const FName GrabAssistName(TEXT("GrabAssistCollision"));
		static const FName OverlapAllDynamicName(TEXT("OverlapAllDynamic"));

		for (UActorComponent* Comp : GetComponents())
		{
			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
			{
				const FName CompName = Prim->GetFName();
				if (CompName == AutoCleanZoneComponentName
					|| CompName == GrabAssistName
					|| Prim->GetCollisionProfileName() == OverlapAllDynamicName)
				{
					continue;
				}

				Prim->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			}
		}
	}
}

void AScrubbyCleaningToolBase::RegisterCleanZone(UPrimitiveComponent* InCleanZone)
{
	if (CleaningToolComponent)
	{
		CleaningToolComponent->RegisterCleanZone(InCleanZone);
	}
}

void AScrubbyCleaningToolBase::HandleToolHolderChanged(APawn* NewHolder, int32 NewHandCount)
{
	BP_OnToolHolderChanged(NewHolder, NewHandCount);
}

void AScrubbyCleaningToolBase::HandleToolCleaningActiveChanged(bool bActive)
{
	BP_OnToolCleaningActiveChanged(bActive);
}

void AScrubbyCleaningToolBase::HandleToolScrubTickApplied(AActor* CleanedActor, float NewProgress)
{
	BP_OnToolScrubTickApplied(CleanedActor, NewProgress);
}
