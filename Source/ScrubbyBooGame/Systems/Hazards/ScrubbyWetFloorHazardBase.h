// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ScrubbyWetFloorHazardBase.generated.h"

class AActor;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyWetFloorSlipped, AActor*, SlippedPawn);

/**
 * Thin server-authoritative base for wet-floor slip hazards.
 * Stepping onto the zone above MinSlipSpeed knocks the player into ragdoll
 * (respecting PostRecoveryRagdollImmunityDuration and automatically spilling held items).
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyWetFloorHazardBase : public AActor
{
	GENERATED_BODY()

public:
	AScrubbyWetFloorHazardBase();

	virtual void BeginPlay() override;

	/** Fires on Server and all Clients when a player slips on this puddle. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Hazards")
	FOnScrubbyWetFloorSlipped OnPlayerSlipped;

protected:
	/** Root scene component for Blueprint placement and decal/mesh visuals. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards")
	TObjectPtr<USceneComponent> RootScene;

	/** Overlap trigger detecting player footsteps on the wet floor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards")
	TObjectPtr<UBoxComponent> SlipTrigger;

	/** Minimum horizontal movement speed (cm/s) required to slip (walking slowly avoids slipping). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards", meta = (ClampMin = "0.0"))
	float MinSlipSpeed = 380.0f;

	/** Ragdoll duration (seconds) when slipping (GDD: 1-2s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards", meta = (ClampMin = "0.5", ClampMax = "5.0"))
	float SlipRagdollDuration = 1.5f;

	/** Forward impulse speed (cm/s) applied on slip. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards", meta = (ClampMin = "0.0"))
	float SlipForwardImpulse = 420.0f;

	/** Cosmetic Blueprint hook fired on all machines when a player slips here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Hazards")
	void BP_OnPlayerSlipped(AActor* SlippedPawn);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnPlayerSlipped(AActor* SlippedPawn);

private:
	UFUNCTION()
	void HandleSlipBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);
};
