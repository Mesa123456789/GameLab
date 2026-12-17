// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Systems/Customize/ScrubbyCustomizeTypes.h"
#include "ScrubbyCustomizeSaveGame.generated.h"

/**
 * Local SaveGame storing the player's customized MainCha__2_ part colors
 * across sessions, Main Menu, Lobby, and Mission levels.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UScrubbyCustomizeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Saved per-slot part colors (Body, Hat, Shirt, Collar, Apron, Pan, Shoes). */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Customize")
	TArray<FScrubbyPartColorEntry> SavedPartColors;

	/** Schema version for forward compatibility. */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Customize")
	int32 SaveVersion = 1;
};
