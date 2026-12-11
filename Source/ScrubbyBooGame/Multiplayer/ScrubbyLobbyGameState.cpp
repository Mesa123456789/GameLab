// Copyright Epic Games, Inc. All Rights Reserved.

#include "Multiplayer/ScrubbyLobbyGameState.h"
#include "Misc/PackageName.h"
#include "Multiplayer/ScrubbyLobbyPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

AScrubbyLobbyGameState::AScrubbyLobbyGameState()
{
	bReplicates = true;
}

void AScrubbyLobbyGameState::ConfigureLobbyInfo(const FString& InRoomName, int32 InMaxPlayers, bool bInAllowSoloHostStart)
{
	if (!HasAuthority())
	{
		return;
	}

	LobbyRoomName = InRoomName.IsEmpty() ? TEXT("ScrubbyBoo Lobby") : InRoomName;
	MaxLobbyPlayers = FMath::Clamp(InMaxPlayers, 1, 16);
	bAllowSoloHostStart = bInAllowSoloHostStart;
	OnRep_LobbyInfoChanged();
}

void AScrubbyLobbyGameState::SetMatchStarting(bool bInStarting)
{
	if (!HasAuthority() || bMatchStarting == bInStarting)
	{
		return;
	}

	bMatchStarting = bInStarting;
	OnRep_MatchStarting();
}

void AScrubbyLobbyGameState::ServerSetStartCountdownState(bool bInActive, float InRemainingSeconds, float InTotalDuration)
{
	if (!HasAuthority())
	{
		return;
	}

	bIsStartCountdownActive = bInActive;
	StartCountdownRemainingSeconds = FMath::Max(0.0f, InRemainingSeconds);
	StartCountdownDurationSeconds = FMath::Max(0.1f, InTotalDuration);
	OnRep_StartCountdown();
}

void AScrubbyLobbyGameState::ServerSetJobSelection(const FString& InMapPath, EScrubbyMissionDifficulty InDifficulty, int32 InSeed)
{
	if (!HasAuthority())
	{
		return;
	}

	const FString CleanPath = InMapPath.TrimStartAndEnd();
	if (!CleanPath.IsEmpty())
	{
		SelectedMapPath = CleanPath;
		if (JobCatalog)
		{
			FScrubbyJobDefinition MatchedJob;
			if (JobCatalog->FindJobByMapPath(CleanPath, MatchedJob))
			{
				SelectedJobId = MatchedJob.JobId;
				SelectedMapPath = MatchedJob.GetMapPackagePath();
			}
			else
			{
				SelectedJobId = NAME_None;
			}
		}
	}
	SelectedDifficulty = InDifficulty;
	SelectedMatchSeed = InSeed;
	OnRep_JobSelection();
}

void AScrubbyLobbyGameState::ServerSetJobCatalog(UScrubbyJobCatalogDataAsset* InCatalog)
{
	if (!HasAuthority())
	{
		return;
	}

	JobCatalog = InCatalog;
	OnRep_JobCatalog();

	if (JobCatalog && SelectedJobId.IsNone() && SelectedMapPath.IsEmpty())
	{
		FScrubbyJobDefinition DefaultJob;
		if (JobCatalog->GetDefaultJob(DefaultJob))
		{
			SelectedJobId = DefaultJob.JobId;
			SelectedMapPath = DefaultJob.GetMapPackagePath();
			OnRep_JobSelection();
		}
	}
}

bool AScrubbyLobbyGameState::ServerSelectJobById(FName JobId, EScrubbyMissionDifficulty InDifficulty, int32 InSeed)
{
	if (!HasAuthority() || !JobCatalog)
	{
		return false;
	}

	FScrubbyJobDefinition FoundJob;
	if (!JobCatalog->FindJobById(JobId, FoundJob))
	{
		return false;
	}

	const FString ResolvedMap = FoundJob.GetMapPackagePath();
	if (ResolvedMap.IsEmpty())
	{
		return false;
	}

	SelectedJobId = FoundJob.JobId;
	SelectedMapPath = ResolvedMap;
	SelectedDifficulty = InDifficulty;
	SelectedMatchSeed = InSeed;
	OnRep_JobSelection();
	return true;
}

bool AScrubbyLobbyGameState::ServerSelectJob(FName JobId)
{
	if (!HasAuthority() || !JobCatalog)
	{
		return false;
	}

	FScrubbyJobDefinition FoundJob;
	if (!JobCatalog->FindJobById(JobId, FoundJob))
	{
		return false;
	}

	const FString ResolvedMap = FoundJob.GetMapPackagePath();
	if (ResolvedMap.IsEmpty())
	{
		return false;
	}

	SelectedJobId = FoundJob.JobId;
	SelectedMapPath = ResolvedMap;
	OnRep_JobSelection();
	return true;
}

void AScrubbyLobbyGameState::ServerSetDifficulty(EScrubbyMissionDifficulty InDifficulty)
{
	if (!HasAuthority() || SelectedDifficulty == InDifficulty)
	{
		return;
	}

	SelectedDifficulty = InDifficulty;
	OnRep_JobSelection();
}

TArray<FScrubbyJobDefinition> AScrubbyLobbyGameState::GetAvailableJobs() const
{
	return JobCatalog ? JobCatalog->GetAvailableJobs() : TArray<FScrubbyJobDefinition>();
}

bool AScrubbyLobbyGameState::GetSelectedJobDefinition(FScrubbyJobDefinition& OutJob) const
{
	if (!JobCatalog)
	{
		return false;
	}

	if (!SelectedJobId.IsNone() && JobCatalog->FindJobById(SelectedJobId, OutJob))
	{
		return true;
	}

	if (!SelectedMapPath.IsEmpty() && JobCatalog->FindJobByMapPath(SelectedMapPath, OutJob))
	{
		return true;
	}

	return false;
}

FText AScrubbyLobbyGameState::GetSelectedJobDisplayName() const
{
	FScrubbyJobDefinition Job;
	if (GetSelectedJobDefinition(Job) && !Job.DisplayName.IsEmpty())
	{
		return Job.DisplayName;
	}

	if (!SelectedMapPath.IsEmpty())
	{
		return FText::FromString(FPackageName::GetShortName(SelectedMapPath));
	}

	return FText::FromString(TEXT("Default Mission"));
}

void AScrubbyLobbyGameState::ServerSetShopCatalog(UScrubbyShopCatalogDataAsset* InCatalog)
{
	if (HasAuthority())
	{
		ShopCatalog = InCatalog;
	}
}

bool AScrubbyLobbyGameState::ServerAddItemToLoadout(AScrubbyLobbyPlayerState* PlayerState, FName ItemId)
{
	if (!HasAuthority() || bMatchStarting || !IsValid(PlayerState) || !ShopCatalog || ItemId.IsNone())
	{
		return false;
	}

	FScrubbyShopItemDefinition ItemDef;
	if (!ShopCatalog->FindItemById(ItemId, ItemDef))
	{
		return false;
	}

	if (GetTotalLoadoutCountForItem(ItemId) >= ItemDef.MaxPerMission)
	{
		return false;
	}

	if (GetAvailableStorageCountForPlayer(PlayerState, ItemId) <= 0)
	{
		return false;
	}

	const int32 OwnerId = PlayerState->GetPlayerId();
	for (FScrubbyMissionLoadoutEntry& Entry : MissionLoadout)
	{
		if (Entry.ItemId == ItemId && Entry.OwnerPlayerId == OwnerId)
		{
			++Entry.Quantity;
			OnRep_MissionLoadout();
			return true;
		}
	}

	FScrubbyMissionLoadoutEntry NewEntry;
	NewEntry.ItemId = ItemId;
	NewEntry.OwnerPlayerId = OwnerId;
	NewEntry.OwnerPlayerName = PlayerState->GetPlayerName();
	const FUniqueNetIdRepl& OwnerUniqueId = PlayerState->GetUniqueId();
	NewEntry.OwnerUniqueNetId = OwnerUniqueId.IsValid() ? OwnerUniqueId->ToString() : FString();
	NewEntry.Quantity = 1;
	MissionLoadout.Add(NewEntry);
	OnRep_MissionLoadout();
	return true;
}

bool AScrubbyLobbyGameState::ServerRemoveItemFromLoadout(AScrubbyLobbyPlayerState* PlayerState, FName ItemId)
{
	if (!HasAuthority() || bMatchStarting || !IsValid(PlayerState) || ItemId.IsNone())
	{
		return false;
	}

	const int32 OwnerId = PlayerState->GetPlayerId();
	for (int32 i = 0; i < MissionLoadout.Num(); ++i)
	{
		if (MissionLoadout[i].ItemId == ItemId && MissionLoadout[i].OwnerPlayerId == OwnerId)
		{
			--MissionLoadout[i].Quantity;
			if (MissionLoadout[i].Quantity <= 0)
			{
				MissionLoadout.RemoveAt(i);
			}
			OnRep_MissionLoadout();
			return true;
		}
	}

	return false;
}

void AScrubbyLobbyGameState::ServerRemoveAllItemsForPlayer(int32 TargetPlayerId)
{
	if (!HasAuthority())
	{
		return;
	}

	bool bRemovedAny = false;
	for (int32 i = MissionLoadout.Num() - 1; i >= 0; --i)
	{
		if (MissionLoadout[i].OwnerPlayerId == TargetPlayerId)
		{
			MissionLoadout.RemoveAt(i);
			bRemovedAny = true;
		}
	}

	if (bRemovedAny)
	{
		OnRep_MissionLoadout();
	}
}

int32 AScrubbyLobbyGameState::GetTotalLoadoutCountForItem(FName ItemId) const
{
	int32 Total = 0;
	for (const FScrubbyMissionLoadoutEntry& Entry : MissionLoadout)
	{
		if (Entry.ItemId == ItemId)
		{
			Total += FMath::Max(0, Entry.Quantity);
		}
	}
	return Total;
}

int32 AScrubbyLobbyGameState::GetPlayerLoadoutCountForItem(int32 TargetPlayerId, FName ItemId) const
{
	int32 Total = 0;
	for (const FScrubbyMissionLoadoutEntry& Entry : MissionLoadout)
	{
		if (Entry.ItemId == ItemId && Entry.OwnerPlayerId == TargetPlayerId)
		{
			Total += FMath::Max(0, Entry.Quantity);
		}
	}
	return Total;
}

int32 AScrubbyLobbyGameState::GetAvailableStorageCountForPlayer(const AScrubbyLobbyPlayerState* PlayerState, FName ItemId) const
{
	if (!IsValid(PlayerState) || ItemId.IsNone())
	{
		return 0;
	}

	const int32 Owned = PlayerState->GetOwnedItemCount(ItemId);
	const int32 InLoadout = GetPlayerLoadoutCountForItem(PlayerState->GetPlayerId(), ItemId);
	return FMath::Max(0, Owned - InLoadout);
}

void AScrubbyLobbyGameState::NotifyLobbyPlayersChanged()
{
	OnLobbyPlayersChanged.Broadcast();
}

TArray<FScrubbyLobbyPlayerInfo> AScrubbyLobbyGameState::GetLobbyPlayers() const
{
	TArray<FScrubbyLobbyPlayerInfo> Result;
	Result.Reserve(PlayerArray.Num());

	for (APlayerState* PS : PlayerArray)
	{
		if (!IsValid(PS))
		{
			continue;
		}

		FScrubbyLobbyPlayerInfo Info;
		Info.PlayerId = PS->GetPlayerId();
		Info.PlayerName = PS->GetPlayerName();

		if (const AScrubbyLobbyPlayerState* LobbyPS = Cast<AScrubbyLobbyPlayerState>(PS))
		{
			Info.bIsReady = LobbyPS->IsLobbyReady();
			Info.bIsHost = LobbyPS->IsLobbyHost();
			Info.OutfitColorIndex = LobbyPS->GetOutfitColorIndex();
		}

		Result.Add(Info);
	}

	Result.Sort([](const FScrubbyLobbyPlayerInfo& A, const FScrubbyLobbyPlayerInfo& B)
	{
		if (A.bIsHost != B.bIsHost)
		{
			return A.bIsHost;
		}
		return A.PlayerId < B.PlayerId;
	});

	return Result;
}

int32 AScrubbyLobbyGameState::GetReadyPlayerCount() const
{
	int32 ReadyCount = 0;
	for (APlayerState* PS : PlayerArray)
	{
		if (const AScrubbyLobbyPlayerState* LobbyPS = Cast<AScrubbyLobbyPlayerState>(PS))
		{
			if (LobbyPS->IsLobbyReady())
			{
				++ReadyCount;
			}
		}
	}
	return ReadyCount;
}

int32 AScrubbyLobbyGameState::GetTotalPlayerCount() const
{
	return PlayerArray.Num();
}

bool AScrubbyLobbyGameState::AreAllPlayersReady() const
{
	if (PlayerArray.Num() == 0)
	{
		return false;
	}

	for (APlayerState* PS : PlayerArray)
	{
		const AScrubbyLobbyPlayerState* LobbyPS = Cast<AScrubbyLobbyPlayerState>(PS);
		if (!LobbyPS || !LobbyPS->IsLobbyReady())
		{
			return false;
		}
	}

	return true;
}

bool AScrubbyLobbyGameState::CanHostStartMatch() const
{
	if (bMatchStarting || PlayerArray.Num() <= 0)
	{
		return false;
	}

	if (PlayerArray.Num() == 1 && bAllowSoloHostStart)
	{
		return true;
	}

	return AreAllPlayersReady();
}

void AScrubbyLobbyGameState::OnRep_LobbyInfoChanged()
{
	OnLobbyInfoChanged.Broadcast();
}

void AScrubbyLobbyGameState::OnRep_MatchStarting()
{
	OnMatchStarting.Broadcast();
}

void AScrubbyLobbyGameState::OnRep_JobSelection()
{
	OnJobSelectionChanged.Broadcast(SelectedMapPath, SelectedDifficulty, SelectedMatchSeed);
}

void AScrubbyLobbyGameState::OnRep_JobCatalog()
{
	OnJobCatalogChanged.Broadcast(JobCatalog);
}

void AScrubbyLobbyGameState::OnRep_MissionLoadout()
{
	OnMissionLoadoutChanged.Broadcast(MissionLoadout);
}

void AScrubbyLobbyGameState::OnRep_StartCountdown()
{
	OnStartCountdownChanged.Broadcast(bIsStartCountdownActive, StartCountdownRemainingSeconds, StartCountdownDurationSeconds);
}

void AScrubbyLobbyGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);
	NotifyLobbyPlayersChanged();
}

void AScrubbyLobbyGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);
	NotifyLobbyPlayersChanged();
}

void AScrubbyLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyLobbyGameState, LobbyRoomName);
	DOREPLIFETIME(AScrubbyLobbyGameState, MaxLobbyPlayers);
	DOREPLIFETIME(AScrubbyLobbyGameState, bAllowSoloHostStart);
	DOREPLIFETIME(AScrubbyLobbyGameState, bMatchStarting);
	DOREPLIFETIME(AScrubbyLobbyGameState, SelectedMapPath);
	DOREPLIFETIME(AScrubbyLobbyGameState, SelectedJobId);
	DOREPLIFETIME(AScrubbyLobbyGameState, SelectedDifficulty);
	DOREPLIFETIME(AScrubbyLobbyGameState, SelectedMatchSeed);
	DOREPLIFETIME(AScrubbyLobbyGameState, JobCatalog);
	DOREPLIFETIME(AScrubbyLobbyGameState, ShopCatalog);
	DOREPLIFETIME(AScrubbyLobbyGameState, MissionLoadout);
	DOREPLIFETIME(AScrubbyLobbyGameState, bIsStartCountdownActive);
	DOREPLIFETIME(AScrubbyLobbyGameState, StartCountdownRemainingSeconds);
	DOREPLIFETIME(AScrubbyLobbyGameState, StartCountdownDurationSeconds);
}
