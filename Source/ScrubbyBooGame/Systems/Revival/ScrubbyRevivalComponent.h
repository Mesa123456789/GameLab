// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "ScrubbyRevivalComponent.generated.h"

class AActor;
class AScrubbyDownedBodyBase;
class AScrubbyRitualItemBase;
class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbySpiritFormChanged, bool, bInSpiritForm);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbySpiritKnockTriggered, FVector, KnockLocation);

/**
 * Modular component attached to AScrubbyPlayerBase managing:
 * - Spawning a draggable AScrubbyDownedBodyBase when Soul-Detached
 * - Spirit Form (ร่างจิต) state + 1-time Spirit Knock distraction per Soul-Detached life
 * - Channeling Revival Ritual (พิธีคืนร่าง) on teammates' downed bodies
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyRevivalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyRevivalComponent();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients when this player enters or exits Spirit Form. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Revival")
	FOnScrubbySpiritFormChanged OnSpiritFormChanged;

	/** Fires on Server and all Clients when Spirit Knock distraction triggers. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Revival")
	FOnScrubbySpiritKnockTriggered OnSpiritKnockTriggered;

	/** Owning client / server call: uses the 1-time Spirit Knock distraction at TargetLocation. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Revival")
	void TriggerSpiritKnock(FVector TargetLocation);

	/** Owning client / server call: starts channeling Revival Ritual on DownedBody. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Revival")
	void BeginReviveBody(AScrubbyDownedBodyBase* DownedBody);

	/** Owning client / server call: stops channeling Revival Ritual on active body. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Revival")
	void EndReviveBody();

	/** Owning client call: starts Talisman + UseTool voice-chant revival on the best floored downed body in range. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Revival")
	bool TryBeginVoiceRevivalFromUseTool();

	/** Owning client call: ends the local voice-chant revival input started by UseTool. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Revival")
	void EndVoiceRevivalFromUseTool();

	/** Returns the AScrubbyRitualItemBase currently held in either hand, or nullptr if none. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	AScrubbyRitualItemBase* GetHeldRitualItem() const;

	/** Returns the best floored (non-carried) downed body within MaxReviveDistanceCm, preferring the aimed target. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	AScrubbyDownedBodyBase* FindBestRevivableDownedBody() const;

	/** Server-only helper cancelling any active revival channel (e.g., hit by Voice Push Spell). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Revival")
	void ServerInterruptActiveRevival();

	/** Returns true while this player is in Spirit Form (Soul-Detached). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool IsInSpiritForm() const { return bIsInSpiritForm; }

	/** Returns true if the 1-time Spirit Knock distraction is still available this Soul-Detached life. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	bool HasSpiritKnockAvailable() const { return bSpiritKnockAvailable; }

	/** Returns the spawned downed body vessel while Soul-Detached (null when alive). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Revival")
	AScrubbyDownedBodyBase* GetSpawnedDownedBody() const { return SpawnedDownedBody; }

protected:
	/** Optional Blueprint subclass of AScrubbyDownedBodyBase spawned on Soul-Detached. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TSubclassOf<AScrubbyDownedBodyBase> DownedBodyClass;

	/** Ghost hearing loudness emitted by 1-time Spirit Knock distraction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival", meta = (ClampMin = "0.1"))
	float SpiritKnockNoiseLoudness = 1.25f;

	/** Maximum range (cm) from Spirit pawn where Spirit Knock can be triggered. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival", meta = (ClampMin = "50.0"))
	float SpiritKnockMaxDistanceCm = 450.0f;

	/** Overlay material applied to other Spirit players' meshes when viewed by a local player who is also in Spirit Form. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<UMaterialInterface> SpiritOverlayMaterial = nullptr;

	/** Replicated Spirit Form status. */
	UPROPERTY(ReplicatedUsing = OnRep_IsInSpiritForm, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bIsInSpiritForm = false;

	/** Replicated availability of the 1-time Spirit Knock distraction. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	bool bSpiritKnockAvailable = false;

	/** Replicated reference to this player's downed body vessel. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Revival")
	TObjectPtr<AScrubbyDownedBodyBase> SpawnedDownedBody = nullptr;

	UFUNCTION()
	void OnRep_IsInSpiritForm();

	UFUNCTION(Server, Reliable)
	void Server_TriggerSpiritKnock(FVector_NetQuantize10 TargetLocation);

	UFUNCTION(Server, Reliable)
	void Server_BeginReviveBody(AScrubbyDownedBodyBase* DownedBody);

	UFUNCTION(Server, Reliable)
	void Server_EndReviveBody();

	UFUNCTION(Server, Reliable)
	void Server_BeginVoiceRevival(AScrubbyDownedBodyBase* DownedBody, AScrubbyRitualItemBase* RitualItem);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnSpiritKnock(FVector_NetQuantize10 KnockLocation);

private:
	UFUNCTION()
	void HandleSoulDetachedChanged(bool bNewSoulDetached);

	UFUNCTION()
	void HandleOwnerRagdollChanged(bool bNewRagdolled);

	void HandleServerVoiceChantResolved(FName SpellId, bool bSucceeded);
	AScrubbyRitualItemBase* GetHeldRitualItemForPawn(const APawn* TargetPawn) const;
	void ApplySpiritFormPawnVisuals(bool bInSpirit, bool bLocalViewerIsSpirit);
	static void RefreshAllSpiritVisualsForLocalViewer(UWorld* World);
	bool HasOwnerAuthority() const;
	bool IsOwnerLocallyControlled() const;

	TWeakObjectPtr<AScrubbyDownedBodyBase> ActiveReviveTarget;
	TWeakObjectPtr<AScrubbyDownedBodyBase> ActiveVoiceReviveTarget;
	TWeakObjectPtr<AScrubbyRitualItemBase> ActiveVoiceReviveTalisman;
	FName ActiveVoiceReviveSpellId = NAME_None;
	bool bLocalVoiceRevivalActive = false;
	TObjectPtr<UMaterialInterface> SavedOverlayMaterial = nullptr;
	bool bHasSavedSpiritCollision = false;
	ECollisionEnabled::Type SavedMeshCollisionEnabled = ECollisionEnabled::QueryAndPhysics;
	ECollisionResponse SavedCapsulePawnResponse = ECR_Block;
	ECollisionResponse SavedCapsulePhysicsBodyResponse = ECR_Block;
	ECollisionResponse SavedCapsuleVisibilityResponse = ECR_Block;
};
