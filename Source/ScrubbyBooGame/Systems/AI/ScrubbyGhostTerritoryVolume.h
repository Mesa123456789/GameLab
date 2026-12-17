// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ScrubbyGhostTerritoryVolume.generated.h"

class UBoxComponent;

/**
 * Optional level-placed territory bounds for ScrubbyBoo ghosts.
 * Assign to a ghost's TerritoryVolume property to constrain roaming and chasing to this room/area.
 * Leave TerritoryVolume unassigned on the ghost to let it roam and chase freely around the map.
 */
UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyGhostTerritoryVolume : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyGhostTerritoryVolume();

	/** Returns true when WorldPoint lies inside this territory box (expanded optionally by ExtraMargin cm). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	bool IsPointInsideTerritory(const FVector& WorldPoint, float ExtraMargin = 0.0f) const;

	/** Clamps WorldPoint to stay within this territory box (inset by BoundaryEdgeInset cm) and projects onto NavMesh when available. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	FVector ClampPointToTerritory(const FVector& WorldPoint, float OverrideInset = -1.0f) const;

	/** Picks a random NavMesh-reachable point inside this territory box. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	bool GetRandomReachablePointInTerritory(FVector& OutLocation, int32 MaxAttempts = 8) const;

	/** Returns the box component defining this territory's bounds. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|AI|Territory")
	UBoxComponent* GetTerritoryBox() const { return TerritoryBox; }

protected:
	/** Box bounds defining the playable room/area for assigned ghosts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Territory")
	TObjectPtr<UBoxComponent> TerritoryBox;

	/** Inset (cm) from the box edge when clamping movement targets so the ghost's capsule stays inside the area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Territory", meta = (ClampMin = "0.0", ClampMax = "200.0"))
	float BoundaryEdgeInset = 45.0f;

	/** If false (default), territory containment checks X/Y footprint only so elevated/lowered room boxes never falsely exclude players. Enable on multi-floor maps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|AI|Territory")
	bool bCheckVerticalBounds = false;
};
