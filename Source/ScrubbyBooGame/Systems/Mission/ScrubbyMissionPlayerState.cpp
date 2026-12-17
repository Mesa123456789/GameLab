// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Mission/ScrubbyMissionPlayerState.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Systems/MapGen/ScrubbyMapGenerator.h"
#include "Systems/Progression/ScrubbyProgressionSubsystem.h"

AScrubbyMissionPlayerState::AScrubbyMissionPlayerState()
{
}

void AScrubbyMissionPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyMissionPlayerState, CurrentDurability);
	DOREPLIFETIME(AScrubbyMissionPlayerState, MaxDurability);
	DOREPLIFETIME(AScrubbyMissionPlayerState, bIsSoulDetached);
	DOREPLIFETIME(AScrubbyMissionPlayerState, FallCount);
	DOREPLIFETIME(AScrubbyMissionPlayerState, RevivesCount);
	DOREPLIFETIME(AScrubbyMissionPlayerState, CoinsEarned);
	DOREPLIFETIME(AScrubbyMissionPlayerState, MopLevel);
	DOREPLIFETIME(AScrubbyMissionPlayerState, BroomLevel);
	DOREPLIFETIME(AScrubbyMissionPlayerState, TrashBagLevel);
	DOREPLIFETIME(AScrubbyMissionPlayerState, SelectedOutfitColorIndex);
	DOREPLIFETIME(AScrubbyMissionPlayerState, ReturnedLoadoutItems);
}

void AScrubbyMissionPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (AScrubbyMissionPlayerState* TargetPS = Cast<AScrubbyMissionPlayerState>(PlayerState))
	{
		TargetPS->CoinsEarned = CoinsEarned;
		TargetPS->MopLevel = MopLevel;
		TargetPS->BroomLevel = BroomLevel;
		TargetPS->TrashBagLevel = TrashBagLevel;
		TargetPS->SelectedOutfitColorIndex = SelectedOutfitColorIndex;
	}
}

void AScrubbyMissionPlayerState::ServerSetDurability(int32 NewCurrent, int32 NewMax)
{
	if (!HasAuthority())
	{
		return;
	}

	const int32 ClampedMax = FMath::Max(1, NewMax);
	const int32 ClampedCurrent = FMath::Clamp(NewCurrent, 0, ClampedMax);
	if (CurrentDurability == ClampedCurrent && MaxDurability == ClampedMax)
	{
		return;
	}

	MaxDurability = ClampedMax;
	CurrentDurability = ClampedCurrent;
	OnRep_Durability();
}

void AScrubbyMissionPlayerState::ServerSetSoulDetached(bool bNewSoulDetached)
{
	if (!HasAuthority() || bIsSoulDetached == bNewSoulDetached)
	{
		return;
	}

	bIsSoulDetached = bNewSoulDetached;
	OnRep_IsSoulDetached();
}

void AScrubbyMissionPlayerState::ServerRecordFall()
{
	if (HasAuthority())
	{
		++FallCount;
	}
}

void AScrubbyMissionPlayerState::ServerRecordRevive()
{
	if (HasAuthority())
	{
		++RevivesCount;
	}
}

void AScrubbyMissionPlayerState::ServerSetCoinsEarned(int32 NewCoinsEarned)
{
	if (!HasAuthority())
	{
		return;
	}

	CoinsEarned = FMath::Max(0, NewCoinsEarned);
	OnRep_CoinsEarned();
}

void AScrubbyMissionPlayerState::ServerSetProgressionSnapshot(int32 InMopLevel, int32 InBroomLevel, int32 InTrashBagLevel, int32 InOutfitColorIndex)
{
	if (!HasAuthority())
	{
		return;
	}

	MopLevel = FMath::Clamp(InMopLevel, 1, 3);
	BroomLevel = FMath::Clamp(InBroomLevel, 1, 3);
	TrashBagLevel = FMath::Clamp(InTrashBagLevel, 1, 3);
	SelectedOutfitColorIndex = FMath::Max(0, InOutfitColorIndex);
}

void AScrubbyMissionPlayerState::ServerGrantExtractedItems(const TArray<FScrubbyOwnedItemStack>& Items)
{
	if (!HasAuthority())
	{
		return;
	}

	ReturnedLoadoutItems = Items;
	OnRep_ReturnedLoadoutItems();
}

void AScrubbyMissionPlayerState::Server_NotifyClientMapReady_Implementation(int32 BuiltGenerationNonce)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AScrubbyMapGenerator> It(World); It; ++It)
	{
		if (AScrubbyMapGenerator* MapGen = *It)
		{
			MapGen->ServerNotifyClientReady(GetPlayerId(), BuiltGenerationNonce);
			break;
		}
	}
}

void AScrubbyMissionPlayerState::OnRep_Durability()
{
	OnPlayerDurabilityUpdated.Broadcast(CurrentDurability, MaxDurability);
}

void AScrubbyMissionPlayerState::OnRep_IsSoulDetached()
{
	OnPlayerSoulDetachedChanged.Broadcast(this, bIsSoulDetached);
}

void AScrubbyMissionPlayerState::OnRep_CoinsEarned()
{
	if (bPersistedMissionCoins || CoinsEarned <= 0)
	{
		return;
	}

	const APlayerController* PC = GetPlayerController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
			{
				bPersistedMissionCoins = true;
				ProgSub->AddCoinsLocal(CoinsEarned);
			}
		}
	}
}

void AScrubbyMissionPlayerState::OnRep_ReturnedLoadoutItems()
{
	if (bPersistedReturnedItems || ReturnedLoadoutItems.Num() == 0)
	{
		return;
	}

	const APlayerController* PC = GetPlayerController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (UScrubbyProgressionSubsystem* ProgSub = GI->GetSubsystem<UScrubbyProgressionSubsystem>())
			{
				bPersistedReturnedItems = true;
				ProgSub->AddStorageItemsLocal(ReturnedLoadoutItems);
			}
		}
	}
}
