// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "ScrubbyRitualItemBase.generated.h"

class APawn;
class UStaticMeshComponent;

/**
 * Replicated talisman / ritual prop used during the Revival Ritual (พิธีคืนร่าง).
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyRitualItemBase : public AActor, public IScrubbyGrabbableInterface
{
	GENERATED_BODY()

public:
	AScrubbyRitualItemBase();

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override { return false; }

protected:
	/** Static mesh representing the ritual talisman or prop. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UStaticMeshComponent> ItemMesh;
};
