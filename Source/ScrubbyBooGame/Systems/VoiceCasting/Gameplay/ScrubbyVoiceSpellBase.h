// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Systems/VoiceCasting/Gameplay/VoiceSpellExecutorInterface.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "ScrubbyVoiceSpellBase.generated.h"

/**
 * Abstract Blueprintable replicated base actor for voice-activated spells.
 * Spawned authoritatively by UVoiceCastingComponent on the server; replicates
 * FVoiceSpellCastContext to all clients with listen-server OnRep parity.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyVoiceSpellBase : public AActor, public IVoiceSpellExecutorInterface
{
	GENERATED_BODY()

public:
	AScrubbyVoiceSpellBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server-only initializer called immediately after deferred/direct spawn. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "ScrubbyBoo|VoiceCasting")
	void InitializeSpell(const FVoiceSpellCastContext& InContext);

	/** Returns the replicated cast context (power, accuracy, caster, aim direction). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|VoiceCasting")
	const FVoiceSpellCastContext& GetCastContext() const { return CastContext; }

	// ~ IVoiceSpellExecutorInterface
	virtual void ExecuteVoiceSpell_Implementation(const FVoiceSpellCastContext& InContext) override;

protected:
	/** Automatic actor lifetime (seconds) set on the server when spawned (0 = infinite). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting", meta = (ClampMin = "0.0", ClampMax = "120.0"))
	float DefaultLifeSpan = 6.0f;

	/** Replicated cast payload initialized on spawn (COND_InitialOnly). */
	UPROPERTY(ReplicatedUsing = OnRep_CastContext, BlueprintReadOnly, Category = "ScrubbyBoo|VoiceCasting")
	FVoiceSpellCastContext CastContext;

	UFUNCTION()
	void OnRep_CastContext();

	/** Cosmetic & setup hook fired on Server (listen server) and all Clients once CastContext replicates. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceCasting")
	void BP_OnSpellInitialized(const FVoiceSpellCastContext& Context);

	/** Authoritative gameplay hook fired on the Server only (spawn projectiles, apply damage, etc.). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceCasting")
	void BP_OnSpellExecutedServer(const FVoiceSpellCastContext& Context);

private:
	bool bHasDispatchedInitializedHook = false;
};
