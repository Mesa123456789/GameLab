// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyImpactableInterface.generated.h"

UINTERFACE(MinimalAPI, BlueprintType)
class UScrubbyImpactableInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Shared interface for actors (Allies, Ghosts, future fragile valuables/props) that react to
 * server-authoritative swung tool/item impacts from UScrubbyGrabSyncComponent.
 */
class SCRUBBYBOOGAME_API IScrubbyImpactableInterface
{
	GENERATED_BODY()

public:
	/**
	 * Server-only hook invoked when a swung held item strikes this actor.
	 * Return true if this actor handled the impact response (e.g., bonk knockback, ghost stun, break).
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Impact")
	bool OnServerToolSwingImpact(const FScrubbySwingImpactInfo& ImpactInfo);
};
