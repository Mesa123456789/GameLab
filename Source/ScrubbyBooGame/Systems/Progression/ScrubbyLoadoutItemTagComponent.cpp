// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Progression/ScrubbyLoadoutItemTagComponent.h"

#include "Net/UnrealNetwork.h"

UScrubbyLoadoutItemTagComponent::UScrubbyLoadoutItemTagComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyLoadoutItemTagComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyLoadoutItemTagComponent, ItemId);
	DOREPLIFETIME(UScrubbyLoadoutItemTagComponent, OwnerPlayerId);
	DOREPLIFETIME(UScrubbyLoadoutItemTagComponent, OwnerPlayerName);
	DOREPLIFETIME(UScrubbyLoadoutItemTagComponent, OwnerUniqueNetId);
	DOREPLIFETIME(UScrubbyLoadoutItemTagComponent, bIsPurchasedLoadoutItem);
}

void UScrubbyLoadoutItemTagComponent::ServerInitializeTag(FName InItemId, int32 InOwnerPlayerId, const FString& InOwnerPlayerName, const FString& InOwnerUniqueNetId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	ItemId = InItemId;
	OwnerPlayerId = InOwnerPlayerId;
	OwnerPlayerName = InOwnerPlayerName;
	OwnerUniqueNetId = InOwnerUniqueNetId;
	bIsPurchasedLoadoutItem = !ItemId.IsNone();
}
