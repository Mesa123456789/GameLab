// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "ScrubbyRitualItemBase.generated.h"

class APawn;
class UStaticMeshComponent;
class UVoiceSpellDefinitionDataAsset;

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
	virtual void OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide Hand, int32 TotalHandsOnActor) override;

	/** Returns the fixed-word per-language chant definition used when holding this talisman to revive a downed player. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	UVoiceSpellDefinitionDataAsset* GetRevivalSpellDefinition() const { return RevivalSpellDefinition; }

	/** Returns true if completing a revival consumes (destroys) this talisman. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool ShouldConsumeOnRevive() const { return bConsumeOnRevive; }

	/** Server-only notification invoked after a voice revival using this talisman succeeds. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	void ServerNotifyRevivalCompleted(APawn* ReviverPawn, APawn* RevivedPawn);

protected:
	/** Cosmetic/VFX hook fired on the Server (and Blueprint) when a revival using this talisman completes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Revival")
	void BP_OnRevivalCompleted(APawn* ReviverPawn, APawn* RevivedPawn);

	/** Static mesh representing the ritual talisman or prop. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UStaticMeshComponent> ItemMesh;

	/** Dedicated fixed-word per-language voice spell DataAsset (e.g. DA_Spell_Revival, bAllowCustomIncantation = false). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UVoiceSpellDefinitionDataAsset> RevivalSpellDefinition = nullptr;

	/** If true, this talisman is released and destroyed after successfully reviving a teammate; if false (default), it is reusable. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bConsumeOnRevive = false;
};
