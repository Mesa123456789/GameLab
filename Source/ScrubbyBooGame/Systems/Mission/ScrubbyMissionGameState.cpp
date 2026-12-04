// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Mission/ScrubbyMissionGameState.h"

#include "Net/UnrealNetwork.h"

AScrubbyMissionGameState::AScrubbyMissionGameState()
{
}

void AScrubbyMissionGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyMissionGameState, MissionPhase);
	DOREPLIFETIME(AScrubbyMissionGameState, MissionEndReason);
	DOREPLIFETIME(AScrubbyMissionGameState, AlivePlayerCount);
	DOREPLIFETIME(AScrubbyMissionGameState, TotalPlayerCount);
	DOREPLIFETIME(AScrubbyMissionGameState, PlayersInExitCount);
	DOREPLIFETIME(AScrubbyMissionGameState, bAllCleaningCompleted);
	DOREPLIFETIME(AScrubbyMissionGameState, MissionSummary);
}

void AScrubbyMissionGameState::ServerSetMissionPhase(EScrubbyMissionPhase NewPhase)
{
	if (!HasAuthority() || MissionPhase == NewPhase)
	{
		return;
	}

	MissionPhase = NewPhase;
	OnRep_MissionPhase();
}

void AScrubbyMissionGameState::ServerUpdatePlayerAndExitCounts(
	int32 NewAliveCount,
	int32 NewTotalCount,
	int32 NewPlayersInExit,
	bool bNewAllCleaningCompleted)
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bExitOrAliveChanged = (AlivePlayerCount != NewAliveCount || PlayersInExitCount != NewPlayersInExit);

	AlivePlayerCount = FMath::Max(0, NewAliveCount);
	TotalPlayerCount = FMath::Max(0, NewTotalCount);
	PlayersInExitCount = FMath::Max(0, NewPlayersInExit);
	bAllCleaningCompleted = bNewAllCleaningCompleted;

	if (bExitOrAliveChanged)
	{
		OnRep_ExitAndPlayerCounts();
	}
}

void AScrubbyMissionGameState::ServerPublishMissionResult(
	EScrubbyMissionPhase TerminalPhase,
	EScrubbyMissionEndReason EndReason,
	const FScrubbyMissionSummary& Summary)
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bPhaseChanged = (MissionPhase != TerminalPhase);
	MissionPhase = TerminalPhase;
	MissionEndReason = EndReason;
	MissionSummary = Summary;

	if (bPhaseChanged)
	{
		OnRep_MissionPhase();
	}
	OnRep_MissionSummary();
}

void AScrubbyMissionGameState::OnRep_MissionPhase()
{
	OnMissionPhaseChanged.Broadcast(MissionPhase);
}

void AScrubbyMissionGameState::OnRep_ExitAndPlayerCounts()
{
	OnExitCountChanged.Broadcast(PlayersInExitCount, AlivePlayerCount);
}

void AScrubbyMissionGameState::OnRep_MissionSummary()
{
	if ((MissionPhase == EScrubbyMissionPhase::Completed || MissionPhase == EScrubbyMissionPhase::Failed) && !bEndedBroadcasted)
	{
		bEndedBroadcasted = true;
		OnMissionEnded.Broadcast(MissionSummary);
	}
}
