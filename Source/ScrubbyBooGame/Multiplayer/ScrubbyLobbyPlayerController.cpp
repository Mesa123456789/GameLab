// Copyright Epic Games, Inc. All Rights Reserved.

#include "Multiplayer/ScrubbyLobbyPlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerState.h"
#include "Multiplayer/ScrubbyLobbyGameMode.h"
#include "Multiplayer/ScrubbyLobbyGameState.h"
#include "Multiplayer/ScrubbyLobbyPlayerState.h"
#include "ScrubbyBooGame.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"

void AScrubbyLobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		PushLocalProgressionToServer();
	}
}

void AScrubbyLobbyPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (IsLocalController())
	{
		PushLocalProgressionToServer();
	}
}

void AScrubbyLobbyPlayerController::PushLocalProgressionToServer()
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
		{
			Server_SyncProgressionFromClient(ProgSub->GetProgressionData());
		}
	}
}

void AScrubbyLobbyPlayerController::RequestSetLobbyReady(bool bReady)
{
	if (!IsLocalController())
	{
		return;
	}

	Server_SetLobbyReady(bReady);
}

void AScrubbyLobbyPlayerController::RequestToggleLobbyReady()
{
	if (!IsLocalController())
	{
		return;
	}

	bool bNextReady = true;
	if (const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		bNextReady = !LobbyPS->IsLobbyReady();
	}

	Server_SetLobbyReady(bNextReady);
}

void AScrubbyLobbyPlayerController::RequestStartMatch(const FString& OverrideMatchMapPath)
{
	if (!IsLocalController())
	{
		return;
	}

	Server_RequestStartMatch(OverrideMatchMapPath);
}

bool AScrubbyLobbyPlayerController::IsLocalLobbyHost() const
{
	if (const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		return LobbyPS->IsLobbyHost();
	}
	return HasAuthority() && IsLocalController();
}

void AScrubbyLobbyPlayerController::Server_SetLobbyReady_Implementation(bool bReady)
{
	const UWorld* World = GetWorld();
	if (const AScrubbyLobbyGameState* LobbyGS = World ? World->GetGameState<AScrubbyLobbyGameState>() : nullptr)
	{
		if (LobbyGS->IsMatchStarting())
		{
			return;
		}
	}

	if (AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		LobbyPS->SetLobbyReady(bReady);
	}
}

void AScrubbyLobbyPlayerController::Server_RequestStartMatch_Implementation(const FString& OverrideMatchMapPath)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost)
	{
		UE_LOG(LogScrubbyBooGame, Warning, TEXT("Non-host player %s attempted to start match."), *GetName());
		return;
	}

	if (AScrubbyLobbyGameMode* LobbyGM = GetWorld() ? GetWorld()->GetAuthGameMode<AScrubbyLobbyGameMode>() : nullptr)
	{
		LobbyGM->TryStartMatch(OverrideMatchMapPath);
	}
}

void AScrubbyLobbyPlayerController::RequestSetOutfitColor(int32 ColorIndex)
{
	if (!IsLocalController())
	{
		return;
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
		{
			ProgSub->SetOutfitColorLocal(ColorIndex);
		}
	}
	Server_SetOutfitColor(ColorIndex);
}

void AScrubbyLobbyPlayerController::RequestPurchaseEquipmentUpgrade(EScrubbyEquipmentType EquipmentType)
{
	if (IsLocalController())
	{
		Server_PurchaseEquipmentUpgrade(EquipmentType);
	}
}

void AScrubbyLobbyPlayerController::RequestBuyShopItem(FName ItemId)
{
	if (IsLocalController() && !ItemId.IsNone())
	{
		Server_BuyShopItem(ItemId);
	}
}

void AScrubbyLobbyPlayerController::RequestAddItemToLoadout(FName ItemId)
{
	if (IsLocalController() && !ItemId.IsNone())
	{
		Server_AddItemToLoadout(ItemId);
	}
}

void AScrubbyLobbyPlayerController::RequestRemoveItemFromLoadout(FName ItemId)
{
	if (IsLocalController() && !ItemId.IsNone())
	{
		Server_RemoveItemFromLoadout(ItemId);
	}
}

void AScrubbyLobbyPlayerController::RequestSetJobSelection(const FString& MapPath, EScrubbyMissionDifficulty Difficulty, int32 Seed)
{
	if (IsLocalController())
	{
		Server_SetJobSelection(MapPath, Difficulty, Seed);
	}
}

void AScrubbyLobbyPlayerController::RequestSelectJobById(FName JobId, EScrubbyMissionDifficulty Difficulty, int32 Seed)
{
	if (IsLocalController() && !JobId.IsNone())
	{
		Server_SelectJobById(JobId, Difficulty, Seed);
	}
}

void AScrubbyLobbyPlayerController::RequestSelectJob(FName JobId)
{
	if (IsLocalController() && !JobId.IsNone())
	{
		Server_SelectJob(JobId);
	}
}

void AScrubbyLobbyPlayerController::RequestSetDifficulty(EScrubbyMissionDifficulty Difficulty)
{
	if (IsLocalController())
	{
		Server_SetDifficulty(Difficulty);
	}
}

void AScrubbyLobbyPlayerController::RequestKickPlayer(APlayerState* TargetPlayer)
{
	if (IsLocalController() && IsValid(TargetPlayer))
	{
		Server_KickPlayer(TargetPlayer);
	}
}

void AScrubbyLobbyPlayerController::Server_SyncProgressionFromClient_Implementation(const FScrubbyPlayerProgressionData& ClientData)
{
	if (AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		LobbyPS->ServerSyncProgressionFromClient(ClientData);
	}
}

void AScrubbyLobbyPlayerController::Server_SetOutfitColor_Implementation(int32 ColorIndex)
{
	if (AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		LobbyPS->ServerSetOutfitColorIndex(ColorIndex);
	}
}

void AScrubbyLobbyPlayerController::Server_PurchaseEquipmentUpgrade_Implementation(EScrubbyEquipmentType EquipmentType)
{
	if (AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		if (LobbyPS->ServerPurchaseEquipmentUpgrade(EquipmentType))
		{
			Client_ApplyAuthoritativeProgression(LobbyPS->GetProgressionData());
		}
	}
}

void AScrubbyLobbyPlayerController::Server_BuyShopItem_Implementation(FName ItemId)
{
	AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr;
	if (!LobbyPS || !LobbyGS)
	{
		return;
	}

	if (LobbyPS->ServerBuyShopItem(ItemId, LobbyGS->GetShopCatalog()))
	{
		Client_ApplyAuthoritativeProgression(LobbyPS->GetProgressionData());
	}
}

void AScrubbyLobbyPlayerController::Server_AddItemToLoadout_Implementation(FName ItemId)
{
	AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr;
	if (LobbyPS && LobbyGS)
	{
		LobbyGS->ServerAddItemToLoadout(LobbyPS, ItemId);
	}
}

void AScrubbyLobbyPlayerController::Server_RemoveItemFromLoadout_Implementation(FName ItemId)
{
	AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr;
	if (LobbyPS && LobbyGS)
	{
		LobbyGS->ServerRemoveItemFromLoadout(LobbyPS, ItemId);
	}
}

void AScrubbyLobbyPlayerController::Server_SetJobSelection_Implementation(const FString& MapPath, EScrubbyMissionDifficulty Difficulty, int32 Seed)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost)
	{
		return;
	}

	if (AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr)
	{
		LobbyGS->ServerSetJobSelection(MapPath, Difficulty, Seed);
	}
}

void AScrubbyLobbyPlayerController::Server_SelectJobById_Implementation(FName JobId, EScrubbyMissionDifficulty Difficulty, int32 Seed)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost)
	{
		return;
	}

	if (AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr)
	{
		LobbyGS->ServerSelectJobById(JobId, Difficulty, Seed);
	}
}

void AScrubbyLobbyPlayerController::Server_SelectJob_Implementation(FName JobId)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost)
	{
		return;
	}

	if (AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr)
	{
		LobbyGS->ServerSelectJob(JobId);
	}
}

void AScrubbyLobbyPlayerController::Server_SetDifficulty_Implementation(EScrubbyMissionDifficulty Difficulty)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost)
	{
		return;
	}

	if (AScrubbyLobbyGameState* LobbyGS = GetWorld() ? GetWorld()->GetGameState<AScrubbyLobbyGameState>() : nullptr)
	{
		LobbyGS->ServerSetDifficulty(Difficulty);
	}
}

void AScrubbyLobbyPlayerController::Server_KickPlayer_Implementation(APlayerState* TargetPlayer)
{
	const AScrubbyLobbyPlayerState* LobbyPS = GetPlayerState<AScrubbyLobbyPlayerState>();
	const bool bIsHost = (LobbyPS && LobbyPS->IsLobbyHost()) || IsLocalController();
	if (!bIsHost || !IsValid(TargetPlayer) || TargetPlayer == LobbyPS)
	{
		return;
	}

	APlayerController* TargetPC = TargetPlayer->GetPlayerController();
	const UWorld* World = GetWorld();
	const AGameModeBase* GM = World ? World->GetAuthGameMode() : nullptr;
	if (TargetPC && GM && GM->GameSession)
	{
		GM->GameSession->KickPlayer(TargetPC, FText::FromString(TEXT("Kicked by host.")));
	}
}

void AScrubbyLobbyPlayerController::Client_ApplyAuthoritativeProgression_Implementation(const FScrubbyPlayerProgressionData& ServerData)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
		{
			ProgSub->ApplyAuthoritativeProgression(ServerData);
		}
	}
}
