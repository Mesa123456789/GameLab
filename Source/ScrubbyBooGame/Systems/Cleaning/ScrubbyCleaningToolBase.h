// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "ScrubbyCleaningToolBase.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;
class UScrubbyCleaningToolComponent;

/**
 * Thin server-authoritative C++ multiplayer base for BP_CleaningTool (and child tools BP_Mop / BP_CobwebBroom).
 * Inherits AStaticMeshActor to preserve Blueprint StaticMeshComponent, physics, grip points, and HeadCleanZone on reparent.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyCleaningToolBase : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AScrubbyCleaningToolBase();

	virtual void BeginPlay() override;

	/** Returns the replicated cleaning tool component owned by this actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Cleaning")
	UScrubbyCleaningToolComponent* GetCleaningToolComponent() const { return CleaningToolComponent; }

	/** Registers a custom clean-zone primitive component with CleaningToolComponent (optional if component is named AutoCleanZoneComponentName). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Cleaning")
	void RegisterCleanZone(UPrimitiveComponent* InCleanZone);

protected:
	/** Replicated holder-lock, IScrubbyGrabbableInterface, and server scrub-timer component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	TObjectPtr<UScrubbyCleaningToolComponent> CleaningToolComponent;

	/** Component name automatically searched and registered in BeginPlay when Blueprint has not explicitly called RegisterCleanZone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	FName AutoCleanZoneComponentName = FName(TEXT("HeadCleanZone"));

	/** When true, solid mesh primitives on this tool ignore ECC_Pawn so unheld/spawned tools never slingshot or block Players or Ghosts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bIgnorePawnCollision = true;

	/** Blueprint hook fired on Server and all Clients whenever the tool's holder pawn or hand count changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnToolHolderChanged(APawn* NewHolder, int32 NewHandCount);

	/** Blueprint hook fired on Server and all Clients whenever active scrubbing starts or stops (drive VFX/SFX here). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnToolCleaningActiveChanged(bool bActive);

	/** Blueprint hook fired on Server whenever a scrub tick applies progress to a matching cleanable target. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Cleaning")
	void BP_OnToolScrubTickApplied(AActor* CleanedActor, float NewProgress);

private:
	UFUNCTION()
	void HandleToolHolderChanged(APawn* NewHolder, int32 NewHandCount);

	UFUNCTION()
	void HandleToolCleaningActiveChanged(bool bActive);

	UFUNCTION()
	void HandleToolScrubTickApplied(AActor* CleanedActor, float NewProgress);
};
