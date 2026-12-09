// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "Shared/ScrubbyImpactableInterface.h"
#include "ScrubbyBreakableCollectibleBase.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyCollectibleBroken, AActor*, InstigatorActor);

/**
 * Thin server-authoritative base for Nobleman breakable collectibles (e.g. vases).
 * Breaking emits loud Ghost AI noise, adds +2 Anger to Nobleman ghosts, and optionally
 * activates a post-break cleanable mess within the round re-dirty budget.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyBreakableCollectibleBase
	: public AActor
	, public IScrubbyGrabbableInterface
	, public IScrubbyImpactableInterface
{
	GENERATED_BODY()

public:
	AScrubbyBreakableCollectibleBase();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients when this collectible shatters. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Hazards")
	FOnScrubbyCollectibleBroken OnCollectibleBroken;

	/** Server-only break trigger (called automatically on heavy impacts/tool swings or manually in BP). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Hazards")
	bool ServerBreakCollectible(AActor* InstigatorActor = nullptr);

	/** Returns true once this collectible has shattered. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Hazards")
	bool IsBroken() const { return bIsBroken; }

	// ~ IScrubbyGrabbableInterface
	virtual bool CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, EScrubbyHoldMode& OutPreferredHoldMode) const override;
	virtual bool AllowsMultiPlayerGrab_Implementation() const override { return false; }

	// ~ IScrubbyImpactableInterface
	virtual bool OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo) override;

protected:
	/** Static mesh component representing the breakable collectible. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards")
	TObjectPtr<UStaticMeshComponent> CollectibleMesh;

	/** Impact speed (cm/s) above which physics collisions shatter the collectible. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards", meta = (ClampMin = "50.0"))
	float BreakImpactSpeedThreshold = 320.0f;

	/** Hearing loudness emitted to nearby ghosts on break. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards", meta = (ClampMin = "0.1"))
	float BreakNoiseLoudness = 1.4f;

	/** Optional Blueprint class implementing UScrubbyCleanableComponent spawned as debris/shards on break (budget-capped). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards")
	TSubclassOf<AActor> DebrisCleanableClass;

	/** Replicated broken state. */
	UPROPERTY(ReplicatedUsing = OnRep_IsBroken, BlueprintReadOnly, Category = "ScrubbyBoo|Hazards")
	bool bIsBroken = false;

	/** Cosmetic Blueprint hook fired on Server and Clients on shatter (swap mesh, spawn shards VFX/SFX). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Hazards")
	void BP_OnBroken();

	UFUNCTION()
	void OnRep_IsBroken();

private:
	UFUNCTION()
	void HandleMeshHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);
};
