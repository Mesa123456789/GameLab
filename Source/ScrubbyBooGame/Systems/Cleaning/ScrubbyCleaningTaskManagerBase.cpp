// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Cleaning/ScrubbyCleaningTaskManagerBase.h"

#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"

AScrubbyCleaningTaskManagerBase::AScrubbyCleaningTaskManagerBase()
{
	PrimaryActorTick.bCanEverTick = false;

	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

	CleaningProgressComponent = CreateDefaultSubobject<UScrubbyCleaningProgressComponent>(TEXT("CleaningProgressComponent"));
}

void AScrubbyCleaningTaskManagerBase::BeginPlay()
{
	if (CleaningProgressComponent)
	{
		CleaningProgressComponent->OnCleaningProgressUpdated.AddUniqueDynamic(this, &AScrubbyCleaningTaskManagerBase::HandleCleaningProgressUpdated);
		CleaningProgressComponent->OnAllCleaningCompleted.AddUniqueDynamic(this, &AScrubbyCleaningTaskManagerBase::HandleAllCleaningCompleted);
	}

	Super::BeginPlay();
}

FScrubbyCleaningProgress AScrubbyCleaningTaskManagerBase::GetReplicatedCleaningProgress() const
{
	return CleaningProgressComponent ? CleaningProgressComponent->GetCleaningProgress() : FScrubbyCleaningProgress();
}

void AScrubbyCleaningTaskManagerBase::HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& Progress)
{
	BP_OnCleaningProgressUpdated(Progress);
}

void AScrubbyCleaningTaskManagerBase::HandleAllCleaningCompleted()
{
	BP_OnAllCleaningCompleted();
}
