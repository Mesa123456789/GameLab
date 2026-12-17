// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/MapGen/ScrubbyMapGenTypes.h"
#include "UObject/Interface.h"
#include "ScrubbyMapRoomInterface.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UScrubbyMapRoomInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Optional interface implemented by BP_Room_* prefabs so AScrubbyMapGenerator
 * passes resolved room metadata, connected doorways, and deterministic MapSeed
 * right after spawning.
 */
class SCRUBBYBOOGAME_API IScrubbyMapRoomInterface
{
	GENERATED_BODY()

public:
	/** Called locally on Server & Clients (for static shells) right after this room prefab spawns. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|MapGen")
	void OnMapRoomInitialized(
		const FScrubbyPlacedRoom& RoomData,
		const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
		int32 MapSeed);
};
