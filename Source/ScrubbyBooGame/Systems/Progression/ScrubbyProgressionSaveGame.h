// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Systems/Progression/ScrubbyProgressionTypes.h"
#include "ScrubbyProgressionSaveGame.generated.h"

/**
 * Local per-player SaveGame storing Coins, Lv.1-3 equipment upgrades, and Locker outfit color.
 */
UCLASS()
class SCRUBBYBOOGAME_API UScrubbyProgressionSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Saved progression snapshot for the local player. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Progression")
	FScrubbyPlayerProgressionData ProgressionData;
};
