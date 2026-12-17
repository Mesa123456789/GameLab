// Copyright Epic Games, Inc. All Rights Reserved.

#include "Multiplayer/ScrubbyLobbyPlayerState.h"
#include "Engine/World.h"
#include "Multiplayer/ScrubbyLobbyGameState.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"
#include "Systems/Progression/ScrubbyShopCatalogDataAsset.h"

AScrubbyLobbyPlayerState::AScrubbyLobbyPlayerState()
{
	bReplicates = true;
}

void AScrubbyLobbyPlayerState::SetLobbyReady(bool bNewReady)
{
	if (!HasAuthority() || bIsLobbyReady == bNewReady)
	{
		return;
	}

	bIsLobbyReady = bNewReady;
	// Listen server does not auto-trigger OnRep_ when mutating locally.
	OnRep_IsLobbyReady();
}

void AScrubbyLobbyPlayerState::SetLobbyHost(bool bNewHost)
{
	if (!HasAuthority() || bIsLobbyHost == bNewHost)
	{
		return;
	}

	bIsLobbyHost = bNewHost;
	OnRep_IsLobbyHost();
}

void AScrubbyLobbyPlayerState::ServerSyncProgressionFromClient(const FScrubbyPlayerProgressionData& ClientData)
{
	if (!HasAuthority())
	{
		return;
	}

	ProgressionData.Coins = FMath::Max(0, ClientData.Coins);
	ProgressionData.MopLevel = FMath::Clamp(ClientData.MopLevel, 1, 3);
	ProgressionData.BroomLevel = FMath::Clamp(ClientData.BroomLevel, 1, 3);
	ProgressionData.TrashBagLevel = FMath::Clamp(ClientData.TrashBagLevel, 1, 3);
	ProgressionData.SelectedOutfitColorIndex = FMath::Max(0, ClientData.SelectedOutfitColorIndex);
	ProgressionData.OwnedStorageItems.Reset();
	for (const FScrubbyOwnedItemStack& Stack : ClientData.OwnedStorageItems)
	{
		if (!Stack.ItemId.IsNone() && Stack.Quantity > 0)
		{
			ProgressionData.AddOwnedItemCount(Stack.ItemId, Stack.Quantity);
		}
	}
	OnRep_ProgressionData();
}

void AScrubbyLobbyPlayerState::ServerSetOutfitColorIndex(int32 NewColorIndex)
{
	if (!HasAuthority())
	{
		return;
	}

	const int32 Clamped = FMath::Max(0, NewColorIndex);
	if (ProgressionData.SelectedOutfitColorIndex == Clamped)
	{
		return;
	}

	ProgressionData.SelectedOutfitColorIndex = Clamped;
	OnRep_ProgressionData();
}

bool AScrubbyLobbyPlayerState::ServerPurchaseEquipmentUpgrade(EScrubbyEquipmentType EquipmentType)
{
	if (!HasAuthority())
	{
		return false;
	}

	const int32 CurrentLevel = ProgressionData.GetLevelForType(EquipmentType);
	const int32 Cost = UScrubbyProgressionSubsystem::GetUpgradeCost(CurrentLevel);
	if (Cost <= 0 || ProgressionData.Coins < Cost)
	{
		return false;
	}

	ProgressionData.Coins -= Cost;
	ProgressionData.SetLevelForType(EquipmentType, CurrentLevel + 1);
	OnRep_ProgressionData();
	return true;
}

bool AScrubbyLobbyPlayerState::ServerBuyShopItem(FName ItemId, const UScrubbyShopCatalogDataAsset* Catalog)
{
	if (!HasAuthority() || !Catalog || ItemId.IsNone())
	{
		return false;
	}

	FScrubbyShopItemDefinition ItemDef;
	if (!Catalog->FindItemById(ItemId, ItemDef) || ItemDef.Cost < 0 || ProgressionData.Coins < ItemDef.Cost)
	{
		return false;
	}

	ProgressionData.Coins -= ItemDef.Cost;
	ProgressionData.AddOwnedItemCount(ItemId, 1);
	OnRep_ProgressionData();
	return true;
}

bool AScrubbyLobbyPlayerState::ServerConsumeStorageItem(FName ItemId, int32 Quantity)
{
	if (!HasAuthority() || ItemId.IsNone() || Quantity <= 0)
	{
		return false;
	}

	if (!ProgressionData.AddOwnedItemCount(ItemId, -Quantity))
	{
		return false;
	}

	OnRep_ProgressionData();
	return true;
}

void AScrubbyLobbyPlayerState::OnRep_IsLobbyReady()
{
	OnLobbyReadyChanged.Broadcast(this, bIsLobbyReady);
	BP_OnLobbyReadyChanged(bIsLobbyReady);
	NotifyGameStateLobbyChanged();
}

void AScrubbyLobbyPlayerState::OnRep_IsLobbyHost()
{
	NotifyGameStateLobbyChanged();
}

void AScrubbyLobbyPlayerState::OnRep_ProgressionData()
{
	OnProgressionDataChanged.Broadcast(ProgressionData);
	BP_OnOutfitColorChanged(ProgressionData.SelectedOutfitColorIndex);
	NotifyGameStateLobbyChanged();
}

void AScrubbyLobbyPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	NotifyGameStateLobbyChanged();
}

void AScrubbyLobbyPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (AScrubbyLobbyPlayerState* TargetPS = Cast<AScrubbyLobbyPlayerState>(PlayerState))
	{
		TargetPS->bIsLobbyReady = bIsLobbyReady;
		TargetPS->bIsLobbyHost = bIsLobbyHost;
		TargetPS->ProgressionData = ProgressionData;
	}
	else if (AScrubbyMissionPlayerState* MissionPS = Cast<AScrubbyMissionPlayerState>(PlayerState))
	{
		MissionPS->ServerSetProgressionSnapshot(
			ProgressionData.MopLevel,
			ProgressionData.BroomLevel,
			ProgressionData.TrashBagLevel,
			ProgressionData.SelectedOutfitColorIndex);
	}
}

void AScrubbyLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyLobbyPlayerState, bIsLobbyReady);
	DOREPLIFETIME(AScrubbyLobbyPlayerState, bIsLobbyHost);
	DOREPLIFETIME(AScrubbyLobbyPlayerState, ProgressionData);
}

void AScrubbyLobbyPlayerState::NotifyGameStateLobbyChanged() const
{
	if (const UWorld* World = GetWorld())
	{
		if (AScrubbyLobbyGameState* LobbyGS = World->GetGameState<AScrubbyLobbyGameState>())
		{
			LobbyGS->NotifyLobbyPlayersChanged();
		}
	}
}
