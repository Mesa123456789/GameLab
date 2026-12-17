// Copyright Epic Games, Inc. All Rights Reserved.

#include "Multiplayer/ScrubbyLobbyStartPlatformBase.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Multiplayer/ScrubbyLobbyGameMode.h"
#include "Multiplayer/ScrubbyLobbyGameState.h"
#include "Multiplayer/ScrubbyLobbyPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Templates/UnrealTemplate.h"
#include "TimerManager.h"

AScrubbyLobbyStartPlatformBase::AScrubbyLobbyStartPlatformBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	PlatformTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("PlatformTrigger"));
	PlatformTrigger->SetupAttachment(RootScene);
	PlatformTrigger->SetBoxExtent(FVector(200.0f, 200.0f, 120.0f));
	PlatformTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PlatformTrigger->SetCollisionResponseToAllChannels(ECR_Overlap);
	PlatformTrigger->SetGenerateOverlapEvents(true);
}

void AScrubbyLobbyStartPlatformBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyLobbyStartPlatformBase, PlayersOnPlatformCount);
	DOREPLIFETIME(AScrubbyLobbyStartPlatformBase, TotalLobbyPlayersCount);
	DOREPLIFETIME(AScrubbyLobbyStartPlatformBase, bCountdownActive);
	DOREPLIFETIME(AScrubbyLobbyStartPlatformBase, CountdownRemainingSeconds);
}

void AScrubbyLobbyStartPlatformBase::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	if (PlatformTrigger)
	{
		PlatformTrigger->OnComponentBeginOverlap.AddDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleTriggerBeginOverlap);
		PlatformTrigger->OnComponentEndOverlap.AddDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleTriggerEndOverlap);

		TArray<AActor*> InitialPawns;
		PlatformTrigger->GetOverlappingActors(InitialPawns, APawn::StaticClass());
		for (AActor* OverlappingActor : InitialPawns)
		{
			if (APawn* Pawn = Cast<APawn>(OverlappingActor))
			{
				OverlappingPawns.Add(Pawn);
			}
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
		{
			LobbyGS->OnLobbyPlayersChanged.AddDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleLobbyPlayersChanged);
		}
	}

	ServerRefreshPlatformState();
}

void AScrubbyLobbyStartPlatformBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimerHandle);

		if (HasAuthority())
		{
			if (AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
			{
				LobbyGS->OnLobbyPlayersChanged.RemoveDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleLobbyPlayersChanged);
			}
		}
	}

	if (HasAuthority() && PlatformTrigger)
	{
		PlatformTrigger->OnComponentBeginOverlap.RemoveDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleTriggerBeginOverlap);
		PlatformTrigger->OnComponentEndOverlap.RemoveDynamic(this, &AScrubbyLobbyStartPlatformBase::HandleTriggerEndOverlap);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyLobbyStartPlatformBase::HandleTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!HasAuthority())
	{
		return;
	}

	if (APawn* Pawn = Cast<APawn>(OtherActor))
	{
		OverlappingPawns.Add(Pawn);
		ServerRefreshPlatformState();
	}
}

void AScrubbyLobbyStartPlatformBase::HandleTriggerEndOverlap(
	UPrimitiveComponent* OverlappedComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	if (!HasAuthority())
	{
		return;
	}

	if (APawn* Pawn = Cast<APawn>(OtherActor))
	{
		OverlappingPawns.Remove(Pawn);
		ServerRefreshPlatformState();
	}
}

void AScrubbyLobbyStartPlatformBase::HandleLobbyPlayersChanged()
{
	if (HasAuthority())
	{
		ServerRefreshPlatformState();
	}
}

void AScrubbyLobbyStartPlatformBase::ServerRefreshPlatformState()
{
	if (!HasAuthority() || bIsRefreshingPlatform)
	{
		return;
	}

	TGuardValue<bool> RefreshGuard(bIsRefreshingPlatform, true);

	UWorld* World = GetWorld();
	AScrubbyLobbyGameState* LobbyGS = World ? World->GetGameState<AScrubbyLobbyGameState>() : nullptr;
	if (!LobbyGS)
	{
		return;
	}

	// Prune stale pawns and collect the PlayerStates currently standing on the platform.
	TSet<const APlayerState*> OnPlatformStates;
	for (auto It = OverlappingPawns.CreateIterator(); It; ++It)
	{
		APawn* Pawn = It->Get();
		if (!IsValid(Pawn))
		{
			It.RemoveCurrent();
			continue;
		}

		if (const APlayerState* PS = Pawn->GetPlayerState())
		{
			OnPlatformStates.Add(PS);
		}
	}

	int32 NewOnCount = 0;
	int32 NewTotalCount = 0;

	for (APlayerState* PS : LobbyGS->PlayerArray)
	{
		AScrubbyLobbyPlayerState* LobbyPS = Cast<AScrubbyLobbyPlayerState>(PS);
		if (!LobbyPS)
		{
			continue;
		}

		++NewTotalCount;
		const bool bOnPlatform = OnPlatformStates.Contains(LobbyPS);
		if (bOnPlatform)
		{
			++NewOnCount;
		}

		if (LobbyPS->IsLobbyReady() != bOnPlatform)
		{
			LobbyPS->SetLobbyReady(bOnPlatform);
		}
	}

	if (PlayersOnPlatformCount != NewOnCount || TotalLobbyPlayersCount != NewTotalCount)
	{
		PlayersOnPlatformCount = NewOnCount;
		TotalLobbyPlayersCount = NewTotalCount;
		OnRep_PlatformOccupancy();
	}

	const bool bAllStandingOnPlatform = !LobbyGS->IsMatchStarting() && NewTotalCount > 0 && NewOnCount == NewTotalCount;
	if (bAllStandingOnPlatform)
	{
		if (!bCountdownActive)
		{
			StartCountdown();
		}
	}
	else if (bCountdownActive)
	{
		CancelCountdown();
	}
}

void AScrubbyLobbyStartPlatformBase::StartCountdown()
{
	if (!HasAuthority() || bCountdownActive)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	bCountdownActive = true;
	CountdownRemainingSeconds = CountdownDurationSeconds;

	if (AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
	{
		LobbyGS->ServerSetStartCountdownState(true, CountdownRemainingSeconds, CountdownDurationSeconds);
	}

	OnRep_CountdownState();

	World->GetTimerManager().SetTimer(
		CountdownTimerHandle,
		this,
		&AScrubbyLobbyStartPlatformBase::HandleCountdownTick,
		CountdownTickIntervalSeconds,
		true);
}

void AScrubbyLobbyStartPlatformBase::CancelCountdown()
{
	if (!HasAuthority())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(CountdownTimerHandle);
	}

	const bool bWasActive = bCountdownActive;
	bCountdownActive = false;
	CountdownRemainingSeconds = 0.0f;

	if (World)
	{
		if (AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
		{
			LobbyGS->ServerSetStartCountdownState(false, 0.0f, CountdownDurationSeconds);
		}
	}

	if (bWasActive)
	{
		OnRep_CountdownState();
	}
}

void AScrubbyLobbyStartPlatformBase::HandleCountdownTick()
{
	if (!HasAuthority())
	{
		return;
	}

	UWorld* World = GetWorld();
	AScrubbyLobbyGameState* LobbyGS = World ? World->GetGameState<AScrubbyLobbyGameState>() : nullptr;
	if (!LobbyGS || LobbyGS->IsMatchStarting() || TotalLobbyPlayersCount <= 0 || PlayersOnPlatformCount < TotalLobbyPlayersCount)
	{
		CancelCountdown();
		return;
	}

	CountdownRemainingSeconds = FMath::Max(0.0f, CountdownRemainingSeconds - CountdownTickIntervalSeconds);

	if (CountdownRemainingSeconds <= KINDA_SMALL_NUMBER)
	{
		World->GetTimerManager().ClearTimer(CountdownTimerHandle);
		bCountdownActive = false;
		CountdownRemainingSeconds = 0.0f;
		LobbyGS->ServerSetStartCountdownState(false, 0.0f, CountdownDurationSeconds);
		OnRep_CountdownState();

		if (AScrubbyLobbyGameMode* LobbyGM = World->GetAuthGameMode<AScrubbyLobbyGameMode>())
		{
			LobbyGM->TryStartMatch(TEXT(""));
		}
		return;
	}

	LobbyGS->ServerSetStartCountdownState(true, CountdownRemainingSeconds, CountdownDurationSeconds);
	OnRep_CountdownState();
}

void AScrubbyLobbyStartPlatformBase::OnRep_PlatformOccupancy()
{
	OnPlatformOccupancyChanged.Broadcast(PlayersOnPlatformCount, TotalLobbyPlayersCount);
	BP_OnPlatformOccupancyChanged(PlayersOnPlatformCount, TotalLobbyPlayersCount);
}

void AScrubbyLobbyStartPlatformBase::OnRep_CountdownState()
{
	OnCountdownStateChanged.Broadcast(bCountdownActive, CountdownRemainingSeconds, CountdownDurationSeconds);
	BP_OnCountdownStateChanged(bCountdownActive, CountdownRemainingSeconds, CountdownDurationSeconds);
}
