// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Progression/ScrubbyEquipmentRackBase.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Multiplayer/ScrubbyLobbyGameState.h"
#include "Multiplayer/ScrubbyLobbyPlayerController.h"
#include "Multiplayer/ScrubbyLobbyPlayerState.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"
#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

AScrubbyEquipmentRackBase::AScrubbyEquipmentRackBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);
}

int32 AScrubbyEquipmentRackBase::GetUpgradeCostForPlayer(const APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType) const
{
	if (!PlayerController)
	{
		return -1;
	}

	if (const AScrubbyLobbyPlayerState* LobbyPS = PlayerController->GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		return UScrubbyProgressionSubsystem::GetUpgradeCost(LobbyPS->GetEquipmentLevel(EquipmentType));
	}

	return -1;
}

bool AScrubbyEquipmentRackBase::CanPlayerAffordUpgrade(const APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType) const
{
	if (!PlayerController)
	{
		return false;
	}

	if (const AScrubbyLobbyPlayerState* LobbyPS = PlayerController->GetPlayerState<AScrubbyLobbyPlayerState>())
	{
		const int32 Cost = UScrubbyProgressionSubsystem::GetUpgradeCost(LobbyPS->GetEquipmentLevel(EquipmentType));
		return Cost > 0 && LobbyPS->GetCoins() >= Cost;
	}

	return false;
}

bool AScrubbyEquipmentRackBase::RequestUpgradeForPlayer(APlayerController* PlayerController, EScrubbyEquipmentType EquipmentType)
{
	AScrubbyLobbyPlayerController* LobbyPC = Cast<AScrubbyLobbyPlayerController>(PlayerController);
	if (!LobbyPC || !LobbyPC->IsLocalController())
	{
		return false;
	}

	LobbyPC->RequestPurchaseEquipmentUpgrade(EquipmentType);
	BP_OnUpgradeRequested(PlayerController, EquipmentType);
	return true;
}

UScrubbyShopCatalogDataAsset* AScrubbyEquipmentRackBase::GetShopCatalog() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
		{
			return LobbyGS->GetShopCatalog();
		}
	}
	return nullptr;
}

bool AScrubbyEquipmentRackBase::RequestBuyItemForPlayer(APlayerController* PlayerController, FName ItemId)
{
	AScrubbyLobbyPlayerController* LobbyPC = Cast<AScrubbyLobbyPlayerController>(PlayerController);
	if (!LobbyPC || !LobbyPC->IsLocalController() || ItemId.IsNone())
	{
		return false;
	}

	LobbyPC->RequestBuyShopItem(ItemId);
	return true;
}

bool AScrubbyEquipmentRackBase::RequestAddToLoadoutForPlayer(APlayerController* PlayerController, FName ItemId)
{
	AScrubbyLobbyPlayerController* LobbyPC = Cast<AScrubbyLobbyPlayerController>(PlayerController);
	if (!LobbyPC || !LobbyPC->IsLocalController() || ItemId.IsNone())
	{
		return false;
	}

	LobbyPC->RequestAddItemToLoadout(ItemId);
	return true;
}

bool AScrubbyEquipmentRackBase::RequestRemoveFromLoadoutForPlayer(APlayerController* PlayerController, FName ItemId)
{
	AScrubbyLobbyPlayerController* LobbyPC = Cast<AScrubbyLobbyPlayerController>(PlayerController);
	if (!LobbyPC || !LobbyPC->IsLocalController() || ItemId.IsNone())
	{
		return false;
	}

	LobbyPC->RequestRemoveItemFromLoadout(ItemId);
	return true;
}
