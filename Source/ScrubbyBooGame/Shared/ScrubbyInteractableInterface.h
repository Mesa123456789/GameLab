// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ScrubbyInteractableInterface.generated.h"

class APlayerController;

/** Decoupled Blueprint/C++ contract for player-driven world & lobby station interaction. */
UINTERFACE(MinimalAPI, Blueprintable)
class UScrubbyInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interface implemented by interactable actors (e.g., BP_EquipmentRack, JobBoard, Locker, Doors).
 * IMPORTANT: In Blueprint implementations, override CanInteract to return true when interaction is allowed.
 */
class SCRUBBYBOOGAME_API IScrubbyInteractableInterface
{
	GENERATED_BODY()

public:
	/** Returns true if InstigatorPC is currently allowed to interact with this actor. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	bool CanInteract(APlayerController* InstigatorPC) const;

	/** Returns the short action label shown in the HUD prompt (e.g., "Open Equipment Rack"). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	FText GetInteractLabel(APlayerController* InstigatorPC) const;

	/** Triggered when the player presses Interact while focusing this actor. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	void OnInteract(APlayerController* InstigatorPC);
};
