// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScrubbyDurabilityComponent.generated.h"

class AActor;
class AController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnScrubbyDurabilityChanged, int32, NewDurability, int32, MaxDurability, int32, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbySoulDetachedChanged, bool, bNewSoulDetached);

/**
 * Server-authoritative 3-step player Durability component (no mid-round regeneration).
 * Reaching 0 durability puts the player into Soul-Detached state, syncing VoiceChat dead channel,
 * dropping held items, and notifying AScrubbyMissionGameMode for Game Over / revival checks.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyDurabilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyDurabilityComponent();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients whenever durability steps change. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Durability")
	FOnScrubbyDurabilityChanged OnDurabilityChanged;

	/** Fires on Server and all Clients when the player enters or recovers from Soul-Detached state. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Durability")
	FOnScrubbySoulDetachedChanged OnSoulDetachedChanged;

	/** Server-only durability reduction (1-3 steps). Respects DamageImmunityDuration. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Durability")
	bool ServerApplyDurabilityLoss(int32 Steps, AActor* DamageCauser = nullptr);

	/** Server-only instant Soul-Detached trigger (e.g., full-power hit from Grown Kuman or Nobleman). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Durability")
	bool ServerForceSoulDetached(AActor* DamageCauser = nullptr);

	/** Server-only revival from Soul-Detached state back into play with RestoredDurability steps. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Durability")
	bool ServerRevivePlayer(int32 RestoredDurability = 1);

	/** Server-only full reset of durability to MaxDurability (e.g., between rounds). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|Durability")
	void ServerResetDurability();

	/** Returns current durability steps [0..MaxDurability]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Durability")
	int32 GetCurrentDurability() const { return CurrentDurability; }

	/** Returns maximum durability steps (default 3). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Durability")
	int32 GetMaxDurability() const { return MaxDurability; }

	/** Returns true when durability reached 0 and the player is Soul-Detached. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Durability")
	bool IsSoulDetached() const { return bIsSoulDetached; }

	/** Returns normalized durability in [0.0, 1.0]. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Durability")
	float GetDurabilityRatio() const;

protected:
	/** Maximum durability steps per round (GDD: 3 steps, no mid-round regen). */
	UPROPERTY(EditDefaultsOnly, Replicated, BlueprintReadOnly, Category = "ScrubbyBoo|Durability", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MaxDurability = 3;

	/** Invulnerability window (seconds) after taking durability loss to prevent multi-hit stunlocks. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Durability", meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float DamageImmunityDuration = 0.75f;

	/** Conversion divisor when receiving legacy float UGameplayStatics::ApplyDamage values > MaxDurability. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Durability", meta = (ClampMin = "1.0"))
	float LegacyDamagePerStep = 35.0f;

	/** Automatically switches UScrubbyVoiceChatComponent between alive proximity and dead spectator channel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Durability")
	bool bAutoSyncVoiceChatDeadChannel = true;

	/** Automatically drops held/dragged items when entering Soul-Detached state. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Durability")
	bool bDropHeldItemsOnSoulDetached = true;

	/** Current replicated durability steps. */
	UPROPERTY(ReplicatedUsing = OnRep_CurrentDurability, BlueprintReadOnly, Category = "ScrubbyBoo|Durability")
	int32 CurrentDurability = 3;

	/** Replicated Soul-Detached status flag. */
	UPROPERTY(ReplicatedUsing = OnRep_IsSoulDetached, BlueprintReadOnly, Category = "ScrubbyBoo|Durability")
	bool bIsSoulDetached = false;

	UFUNCTION()
	void OnRep_CurrentDurability();

	UFUNCTION()
	void OnRep_IsSoulDetached();

private:
	UFUNCTION()
	void HandleOwnerTakeAnyDamage(
		AActor* DamagedActor,
		float Damage,
		const class UDamageType* DamageType,
		AController* InstigatedBy,
		AActor* DamageCauser);

	bool HasOwnerAuthority() const;
	void SyncMissionStateAndSideEffects(bool bJustBecameSoulDetached);

	int32 LastBroadcastDurability = 3;
	double LastDamageServerTime = -1000.0;
};
