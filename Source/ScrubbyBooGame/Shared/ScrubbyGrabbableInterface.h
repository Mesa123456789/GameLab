// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyGrabbableInterface.generated.h"

class APawn;

/** Decoupled Blueprint/C++ contract allowing Grab sync to notify Tools, Props, and Valuables without hard casts. */
UINTERFACE(MinimalAPI, Blueprintable)
class UScrubbyGrabbableInterface : public UInterface
{
	GENERATED_BODY()
};

/** Interface implemented by grabbable actors or components (e.g., UScrubbyCleaningToolComponent, valuables). */
class SCRUBBYBOOGAME_API IScrubbyGrabbableInterface
{
	GENERATED_BODY()

public:
	/** Server-side query determining whether GrabberPawn can acquire this target and its preferred hold mode. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	bool CanBeGrabbedBy(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const;

	/** Returns true if multiple different players may hold this actor simultaneously (e.g., heavy props). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	bool AllowsMultiPlayerGrab() const;

	/** Returns true when this actor manages its own physics/collision while held (e.g., carried ragdoll with dangling limbs). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	bool ManagesOwnHeldPhysics() const;

	/** Server notification fired after GrabberPawn acquires this actor with the given hand. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void OnServerGrabbed(APawn* GrabberPawn, EScrubbyHandSide Hand, int32 TotalHandsOnActor);

	/** Server notification fired after PreviousGrabberPawn releases this actor from the given hand. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void OnServerReleased(APawn* PreviousGrabberPawn, EScrubbyHandSide Hand, int32 RemainingHandsOnActor);

	/** Server notification fired when the holder presses or releases primary scrub/use input (e.g., F). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "ScrubbyBoo|Grab")
	void OnServerScrubInputChanged(APawn* HolderPawn, bool bScrubHeld);
};
