// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Mission/ScrubbyMissionGameMode.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "ScrubbyBooGame.h"
#include "Systems/Cleaning/ScrubbyCleaningProgressComponent.h"
#include "Systems/Director/ScrubbyChaosDirectorSubsystem.h"
#include "Systems/MapGen/ScrubbyMapGenerator.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "Systems/Mission/ScrubbyExitZoneBase.h"
#include "Systems/Mission/ScrubbyMissionGameState.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Progression/ScrubbyLoadoutItemTagComponent.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"

AScrubbyMissionGameMode::AScrubbyMissionGameMode()
{
	GameStateClass = AScrubbyMissionGameState::StaticClass();
	PlayerStateClass = AScrubbyMissionPlayerState::StaticClass();
	bUseSeamlessTravel = true;
}

void AScrubbyMissionGameMode::BeginPlay()
{
	Super::BeginPlay();

	MissionStartServerTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	if (const UGameInstance* GI = GetGameInstance())
	{
		if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
		{
			const FScrubbyPendingJobTransit PendingJob = ProgSub->GetPendingMissionJob();
			if (PendingJob.bHasPendingJob)
			{
				ActiveJobId = PendingJob.JobId;
				ActiveJobDisplayName = PendingJob.DisplayName;
				ActiveJobRewardMultiplier = FMath::Max(0.1f, PendingJob.RewardMultiplier);
				ActiveMapThemePath = PendingJob.MapThemePath;
				MissionDifficulty = PendingJob.Difficulty;
				if (PendingJob.MatchSeed != 0)
				{
					MatchSeed = PendingJob.MatchSeed;
				}

				ProgSub->ServerClearPendingMissionJob();
			}
		}
	}

	if (MatchSeed == 0)
	{
		MatchSeed = FMath::Rand();
	}

	bool bRanProceduralMapGen = false;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AScrubbyMapGenerator> It(World); It; ++It)
		{
			if (AScrubbyMapGenerator* MapGen = *It)
			{
				if (MapGen->ShouldAutoGenerateFromMissionGameMode())
				{
					UScrubbyMapThemeDataAsset* SelectedTheme = ActiveMapThemePath.IsValid()
						? Cast<UScrubbyMapThemeDataAsset>(ActiveMapThemePath.TryLoad())
						: nullptr;
					MapGen->ServerGenerateMap(MatchSeed, SelectedTheme, MissionDifficulty);
					if (MapGen->GetResolvedSeed() != 0)
					{
						MatchSeed = MapGen->GetResolvedSeed();
					}
					bRanProceduralMapGen = true;
				}
				break;
			}
		}
	}

	TryBindCleaningProgress();
	if (bRanProceduralMapGen && BoundCleaningProgress.IsValid())
	{
		BoundCleaningProgress->RefreshTotalsFromWorld();
	}
	if (bEnablePlayerCountTaskScaling && BoundCleaningProgress.IsValid())
	{
		const int32 PlayerCount = GetNumPlayers();
		if (PlayerCount > 0)
		{
			BoundCleaningProgress->ServerApplyPlayerCountScalingAndSeed(PlayerCount, MatchSeed);
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (UScrubbyChaosDirectorSubsystem* Director = World->GetSubsystem<UScrubbyChaosDirectorSubsystem>())
		{
			Director->ConfigureDirector(MatchSeed, MissionDifficulty);
			Director->StartDirector();
		}
	}

	EvaluateMissionState();
}

void AScrubbyMissionGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReturnToLobbyTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyMissionGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	EvaluateMissionState();
}

void AScrubbyMissionGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	EvaluateMissionState();
}

void AScrubbyMissionGameMode::TryBindCleaningProgress()
{
	if (BoundCleaningProgress.IsValid())
	{
		return;
	}

	if (UScrubbyCleaningProgressComponent* ProgressComp = UScrubbyCleaningProgressComponent::FindInWorld(this))
	{
		BoundCleaningProgress = ProgressComp;
		ProgressComp->OnCleaningProgressUpdated.AddUniqueDynamic(this, &AScrubbyMissionGameMode::HandleCleaningProgressUpdated);
		ProgressComp->OnAllCleaningCompleted.AddUniqueDynamic(this, &AScrubbyMissionGameMode::HandleAllCleaningCompleted);
	}
}

void AScrubbyMissionGameMode::HandleCleaningProgressUpdated(const FScrubbyCleaningProgress& /*Progress*/)
{
	EvaluateMissionState();
}

void AScrubbyMissionGameMode::HandleAllCleaningCompleted()
{
	EvaluateMissionState();
}

void AScrubbyMissionGameMode::NotifyPlayerSoulDetachedChanged(AController* /*PlayerController*/, bool /*bSoulDetached*/)
{
	if (!HasAuthority())
	{
		return;
	}

	EvaluateMissionState();
}

void AScrubbyMissionGameMode::ServerNotifyExitZonePlayersChanged(int32 NewPlayersInExitCount)
{
	if (!HasAuthority())
	{
		return;
	}

	PlayersInExitCount = FMath::Max(0, NewPlayersInExitCount);
	EvaluateMissionState();
}

void AScrubbyMissionGameMode::ServerAbortMission()
{
	if (!HasAuthority() || bHasEnded)
	{
		return;
	}

	EndMission(false, EScrubbyMissionEndReason::TeamAborted);
}

void AScrubbyMissionGameMode::ServerReturnToLobby()
{
	if (!HasAuthority() || ReturnLobbyMapPath.IsEmpty())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReturnToLobbyTimerHandle);
		bUseSeamlessTravel = bUseSeamlessTravelForReturnToLobby;
		UE_LOG(LogScrubbyBooGame, Log, TEXT("Mission returning to Lobby: %s (Seamless=%s)"),
			*ReturnLobbyMapPath,
			bUseSeamlessTravel ? TEXT("true") : TEXT("false"));
		World->ServerTravel(ReturnLobbyMapPath + TEXT("?listen"), false, false);
	}
}

void AScrubbyMissionGameMode::EvaluateMissionState()
{
	if (!HasAuthority() || bHasEnded)
	{
		return;
	}

	TryBindCleaningProgress();

	AScrubbyMissionGameState* MissionGS = GetGameState<AScrubbyMissionGameState>();
	if (!MissionGS)
	{
		return;
	}

	int32 TotalPlayers = 0;
	int32 AlivePlayers = 0;

	for (APlayerState* PS : MissionGS->PlayerArray)
	{
		if (!IsValid(PS) || PS->IsOnlyASpectator())
		{
			continue;
		}

		++TotalPlayers;

		bool bSoulDetached = false;
		if (const AScrubbyMissionPlayerState* MissionPS = Cast<AScrubbyMissionPlayerState>(PS))
		{
			bSoulDetached = MissionPS->IsSoulDetached();
		}
		else if (const APawn* Pawn = PS->GetPawn())
		{
			if (const UScrubbyDurabilityComponent* DurabilityComp = Pawn->FindComponentByClass<UScrubbyDurabilityComponent>())
			{
				bSoulDetached = DurabilityComp->IsSoulDetached();
			}
		}

		if (!bSoulDetached)
		{
			++AlivePlayers;
		}
	}

	bool bAllCleaningCompleted = false;
	if (const UScrubbyCleaningProgressComponent* ProgressComp = BoundCleaningProgress.Get())
	{
		bAllCleaningCompleted = ProgressComp->GetCleaningProgress().bAllCompleted;
	}

	MissionGS->ServerUpdatePlayerAndExitCounts(AlivePlayers, TotalPlayers, PlayersInExitCount, bAllCleaningCompleted);

	if (TotalPlayers > 0 && AlivePlayers == 0)
	{
		EndMission(false, EScrubbyMissionEndReason::AllPlayersSoulDetached);
		return;
	}

	if (bAllCleaningCompleted)
	{
		MissionGS->ServerSetMissionPhase(EScrubbyMissionPhase::ReadyToExtract);

		if (AlivePlayers > 0 && PlayersInExitCount >= AlivePlayers)
		{
			EndMission(true, EScrubbyMissionEndReason::ExtractedClean);
		}
	}
	else if (MissionGS->GetMissionPhase() == EScrubbyMissionPhase::ReadyToExtract)
	{
		MissionGS->ServerSetMissionPhase(EScrubbyMissionPhase::InProgress);
	}
}

void AScrubbyMissionGameMode::EndMission(bool bSuccess, EScrubbyMissionEndReason EndReason)
{
	if (!HasAuthority() || bHasEnded)
	{
		return;
	}

	bHasEnded = true;

	UWorld* World = GetWorld();
	if (World)
	{
		if (UScrubbyChaosDirectorSubsystem* Director = World->GetSubsystem<UScrubbyChaosDirectorSubsystem>())
		{
			Director->StopDirector();
		}
	}
	const double CurrentTime = World ? World->GetTimeSeconds() : MissionStartServerTime;

	FScrubbyMissionSummary Summary;
	Summary.bSuccess = bSuccess;
	Summary.EndReason = EndReason;
	Summary.ElapsedSeconds = static_cast<float>(FMath::Max(0.0, CurrentTime - MissionStartServerTime));

	if (const UScrubbyCleaningProgressComponent* ProgressComp = BoundCleaningProgress.Get())
	{
		Summary.FinalCleanPercent = ProgressComp->GetOverallCompletedPercent();
	}
	else
	{
		Summary.FinalCleanPercent = bSuccess ? 100.0f : 0.0f;
	}

	AScrubbyMissionGameState* MissionGS = GetGameState<AScrubbyMissionGameState>();
	int32 TotalPlayers = 0;

	if (MissionGS)
	{
		for (APlayerState* PS : MissionGS->PlayerArray)
		{
			if (const AScrubbyMissionPlayerState* MissionPS = Cast<AScrubbyMissionPlayerState>(PS))
			{
				++TotalPlayers;
				Summary.TotalFalls += MissionPS->GetFallCount();
				Summary.TotalRevives += MissionPS->GetRevivesCount();
			}
		}
	}

	Summary.BaseCoinReward = bSuccess
		? FMath::Max(0, FMath::RoundToInt(static_cast<float>(BaseWinCoins) * ActiveJobRewardMultiplier))
		: 0;
	Summary.BonusCoinReward = bSuccess ? ComputeBonusCoins(Summary.TotalFalls, TotalPlayers) : 0;

	const int32 TotalPerPlayer = Summary.BaseCoinReward + Summary.BonusCoinReward;
	if (MissionGS)
	{
		for (APlayerState* PS : MissionGS->PlayerArray)
		{
			if (AScrubbyMissionPlayerState* MissionPS = Cast<AScrubbyMissionPlayerState>(PS))
			{
				MissionPS->ServerSetCoinsEarned(TotalPerPlayer);
			}
		}

		// Phasmophobia physical extraction rule: any purchased item physically brought back to an Exit Zone
		// upon mission win returns to its owner's Storage (even if a teammate carried it out after owner died).
		if (bSuccess && World)
		{
			TArray<UScrubbyLoadoutItemTagComponent*> ExtractedTags;
			for (TActorIterator<AScrubbyExitZoneBase> It(World); It; ++It)
			{
				if (const AScrubbyExitZoneBase* ExitZone = *It)
				{
					ExitZone->CollectExtractedPurchasedItems(ExtractedTags);
				}
			}

			TMap<AScrubbyMissionPlayerState*, TArray<FScrubbyOwnedItemStack>> ReturnedByPlayer;
			for (const UScrubbyLoadoutItemTagComponent* Tag : ExtractedTags)
			{
				if (!Tag || !Tag->IsPurchasedLoadoutItem())
				{
					continue;
				}

				AScrubbyMissionPlayerState* OwnerPS = nullptr;
				const FString& TagNetId = Tag->GetOwnerUniqueNetId();
				for (APlayerState* PS : MissionGS->PlayerArray)
				{
					if (AScrubbyMissionPlayerState* Candidate = Cast<AScrubbyMissionPlayerState>(PS))
					{
						const FUniqueNetIdRepl& CandidateUniqueId = Candidate->GetUniqueId();
						const FString CandidateNetId = CandidateUniqueId.IsValid() ? CandidateUniqueId->ToString() : FString();
						if (!TagNetId.IsEmpty() && CandidateNetId == TagNetId)
						{
							OwnerPS = Candidate;
							break;
						}
						if (Candidate->GetPlayerId() == Tag->GetOwnerPlayerId()
							|| (!Tag->GetOwnerPlayerName().IsEmpty() && Candidate->GetPlayerName() == Tag->GetOwnerPlayerName()))
						{
							OwnerPS = Candidate;
							break;
						}
					}
				}

				if (OwnerPS)
				{
					UE_LOG(LogScrubbyBooGame, Log, TEXT("[ExitZone] Returning extracted item '%s' to buyer '%s' (PlayerId=%d)."),
						*Tag->GetItemId().ToString(), *OwnerPS->GetPlayerName(), OwnerPS->GetPlayerId());

					TArray<FScrubbyOwnedItemStack>& Stacks = ReturnedByPlayer.FindOrAdd(OwnerPS);
					bool bMerged = false;
					for (FScrubbyOwnedItemStack& Stack : Stacks)
					{
						if (Stack.ItemId == Tag->GetItemId())
						{
							++Stack.Quantity;
							bMerged = true;
							break;
						}
					}
					if (!bMerged)
					{
						FScrubbyOwnedItemStack NewStack;
						NewStack.ItemId = Tag->GetItemId();
						NewStack.Quantity = 1;
						Stacks.Add(NewStack);
					}
				}
				else
				{
					UE_LOG(LogScrubbyBooGame, Warning,
						TEXT("[ExitZone] Could not match buyer for extracted item '%s' (OwnerName='%s', OwnerPlayerId=%d, OwnerNetId='%s')."),
						*Tag->GetItemId().ToString(), *Tag->GetOwnerPlayerName(), Tag->GetOwnerPlayerId(), *TagNetId);
				}
			}

			for (const TPair<AScrubbyMissionPlayerState*, TArray<FScrubbyOwnedItemStack>>& Pair : ReturnedByPlayer)
			{
				if (Pair.Key)
				{
					Pair.Key->ServerGrantExtractedItems(Pair.Value);
				}
			}
		}

		const EScrubbyMissionPhase TerminalPhase = bSuccess ? EScrubbyMissionPhase::Completed : EScrubbyMissionPhase::Failed;
		MissionGS->ServerPublishMissionResult(TerminalPhase, EndReason, Summary);
	}

	UE_LOG(LogScrubbyBooGame, Log, TEXT("Mission ended: Success=%s Reason=%d Clean=%.1f%% Coins=%d+%d"),
		bSuccess ? TEXT("true") : TEXT("false"),
		static_cast<int32>(EndReason),
		Summary.FinalCleanPercent,
		Summary.BaseCoinReward,
		Summary.BonusCoinReward);

	BP_OnMissionEnded(Summary);

	if (ReturnToLobbyDelaySeconds > 0.0f && World && !ReturnLobbyMapPath.IsEmpty())
	{
		World->GetTimerManager().SetTimer(
			ReturnToLobbyTimerHandle,
			this,
			&AScrubbyMissionGameMode::ServerReturnToLobby,
			ReturnToLobbyDelaySeconds,
			false);
	}
}

int32 AScrubbyMissionGameMode::ComputeBonusCoins(int32 TotalFalls, int32 TotalPlayers) const
{
	if (MaxBonusCoins <= 0)
	{
		return 0;
	}

	if (TotalFalls <= 0)
	{
		return MaxBonusCoins;
	}

	if (TotalPlayers > 0 && TotalFalls <= TotalPlayers)
	{
		return FMath::Max(0, MaxBonusCoins - 1);
	}

	return FMath::Min(1, MaxBonusCoins);
}
