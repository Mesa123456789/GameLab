// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScrubbyLoadoutItemTagComponent.generated.h"

/**
 * Replicated tag component dynamically attached to purchased Lobby Loadout items spawned in a match.
 * Tracks who owns the item so if anyone (even a teammate after the owner dies) brings it to
 * the Extraction Zone upon Mission Win, it is returned to the owner's Storage.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyLoadoutItemTagComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyLoadoutItemTagComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server-only initializer binding this spawned item to its catalog ItemId and owning player. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Shop")
	void ServerInitializeTag(FName InItemId, int32 InOwnerPlayerId, const FString& InOwnerPlayerName, const FString& InOwnerUniqueNetId = TEXT(""));

	/** Returns the catalog ItemId of this purchased item. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	FName GetItemId() const { return ItemId; }

	/** Returns the Lobby PlayerId of the player who brought this item. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	int32 GetOwnerPlayerId() const { return OwnerPlayerId; }

	/** Returns the display name of the player who brought this item. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	const FString& GetOwnerPlayerName() const { return OwnerPlayerName; }

	/** Returns the UniqueNetId string of the player who brought this item (empty if unavailable). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	const FString& GetOwnerUniqueNetId() const { return OwnerUniqueNetId; }

	/** Returns true if this actor is a purchased Loadout item (false for free default starter items). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Shop")
	bool IsPurchasedLoadoutItem() const { return bIsPurchasedLoadoutItem; }

protected:
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FName ItemId = NAME_None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	int32 OwnerPlayerId = INDEX_NONE;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FString OwnerPlayerName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	FString OwnerUniqueNetId;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Shop")
	bool bIsPurchasedLoadoutItem = false;
};
