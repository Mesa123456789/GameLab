// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Director/ScrubbyChaosDirectorSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Systems/AI/ScrubbyGhostBehaviorBase.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"

bool UScrubbyChaosDirectorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_Client;
}

void UScrubbyChaosDirectorSubsystem::Deinitialize()
{
	StopDirector();
	Super::Deinitialize();
}

void UScrubbyChaosDirectorSubsystem::ConfigureDirector(int32 InSeed, EScrubbyMissionDifficulty InDifficulty)
{
	MatchSeed = InSeed;
	Difficulty = InDifficulty;
	RandomStream.Initialize(MatchSeed);
}

void UScrubbyChaosDirectorSubsystem::StartDirector()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || bDirectorRunning)
	{
		return;
	}

	bDirectorRunning = true;
	TriggeredEventCount = 0;
	RandomStream.Initialize(MatchSeed);

	const float InitialDelay = RandomStream.FRandRange(20.0f, 35.0f) * GetDifficultyCooldownMultiplier();
	NextAllowedEventTime = World->GetTimeSeconds() + static_cast<double>(InitialDelay);

	World->GetTimerManager().SetTimer(
		DirectorTickTimerHandle,
		this,
		&UScrubbyChaosDirectorSubsystem::EvaluateDirectorTick,
		1.0f,
		true);
}

void UScrubbyChaosDirectorSubsystem::StopDirector()
{
	bDirectorRunning = false;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DirectorTickTimerHandle);
	}
}

void UScrubbyChaosDirectorSubsystem::EvaluateDirectorTick()
{
	UWorld* World = GetWorld();
	if (!World || !bDirectorRunning)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	if (LatestEventRecord.State == EScrubbyChaosEventState::Active)
	{
		if ((Now - LatestEventRecord.ActivatedServerTime) >= static_cast<double>(ActiveEventWindowSeconds))
		{
			LatestEventRecord.State = EScrubbyChaosEventState::Resolved;
			OnChaosEventStateChanged.Broadcast(LatestEventRecord);
		}
		return;
	}

	float CleanPercent = 0.0f;
	if (const UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		CleanPercent = ProgressComp->GetOverallCompletedPercent();
		if (ProgressComp->GetCleaningProgress().bAllCompleted)
		{
			// GDD §09: Never lock cleaning at 99% or force artificial delays once tasks finish.
			return;
		}
	}

	// Accelerate remaining event window if team progresses rapidly (>= 75% clean).
	const double EffectiveReadyTime = (CleanPercent >= 75.0f)
		? (NextAllowedEventTime - 15.0)
		: NextAllowedEventTime;

	if (Now >= EffectiveReadyTime)
	{
		TriggerNextEvent(Now);
	}
}

void UScrubbyChaosDirectorSubsystem::TriggerNextEvent(double Now)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	AActor* TargetPawn = SelectReadyTargetPawn();
	if (!IsValid(TargetPawn))
	{
		return;
	}

	float CleanPercent = 0.0f;
	if (const UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		CleanPercent = ProgressComp->GetOverallCompletedPercent();
	}

	const EScrubbyChaosEventType SelectedType = SelectEventTypeForProgress(CleanPercent);
	const FVector TargetLoc = TargetPawn->GetActorLocation();

	LatestEventRecord.EventType = SelectedType;
	LatestEventRecord.State = EScrubbyChaosEventState::Pending;
	LatestEventRecord.TargetActor = TargetPawn;
	OnChaosEventStateChanged.Broadcast(LatestEventRecord);

	// Dispatch directive to active ghosts without fabricating artificial jumps or hard-scripting player actions.
	const bool bUrgent = (SelectedType == EScrubbyChaosEventType::CloseConfrontation || SelectedType == EScrubbyChaosEventType::LateGameCombined);
	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		if (AScrubbyGhostCharacter* Ghost = *It)
		{
			if (UScrubbyGhostBehaviorBase* Behavior = Ghost->FindComponentByClass<UScrubbyGhostBehaviorBase>())
			{
				Behavior->OnChaosDirectorStimulus(TargetLoc, TargetPawn, bUrgent);
			}
		}
	}

	++TriggeredEventCount;
	LatestEventRecord.State = EScrubbyChaosEventState::Active;
	LatestEventRecord.ActivatedServerTime = Now;
	OnChaosEventStateChanged.Broadcast(LatestEventRecord);

	const float BaseCooldown = RandomStream.FRandRange(MinEventCooldownSeconds, MaxEventCooldownSeconds);
	NextAllowedEventTime = Now + static_cast<double>(BaseCooldown * GetDifficultyCooldownMultiplier());
}

EScrubbyChaosEventType UScrubbyChaosDirectorSubsystem::SelectEventTypeForProgress(float CleanPercent) const
{
	if (CleanPercent >= 80.0f)
	{
		return EScrubbyChaosEventType::LateGameCombined;
	}

	if (CleanPercent >= 50.0f)
	{
		return (RandomStream.FRand() < 0.5f)
			? EScrubbyChaosEventType::CloseConfrontation
			: EScrubbyChaosEventType::InterruptTeammate;
	}

	return (RandomStream.FRand() < 0.5f)
		? EScrubbyChaosEventType::FollowWorker
		: EScrubbyChaosEventType::ApproachHarass;
}

AActor* UScrubbyChaosDirectorSubsystem::SelectReadyTargetPawn() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	TArray<APawn*> Candidates;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!IsValid(Pawn))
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

		Candidates.Add(Pawn);
	}

	if (Candidates.Num() == 0)
	{
		return nullptr;
	}

	const int32 Index = RandomStream.RandRange(0, Candidates.Num() - 1);
	return Candidates[Index];
}

float UScrubbyChaosDirectorSubsystem::GetDifficultyCooldownMultiplier() const
{
	switch (Difficulty)
	{
	case EScrubbyMissionDifficulty::Easy:
		return 1.25f;
	case EScrubbyMissionDifficulty::Hard:
		return 0.78f;
	case EScrubbyMissionDifficulty::Normal:
	default:
		return 1.0f;
	}
}
