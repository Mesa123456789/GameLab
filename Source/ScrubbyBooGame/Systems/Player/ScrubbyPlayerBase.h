// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "ScrubbyPlayerBase.generated.h"

class AActor;
class AController;
class APlayerController;
class UScrubbyGrabSyncComponent;
class UScrubbyPlayerPhysicsComponent;

/**
 * Thin server-authoritative C++ multiplayer Character base for BP_PlayerFoundation.
 * Configures actor/movement replication and owns UScrubbyGrabSyncComponent without adding
 * any camera, mesh, or input subobjects so Blueprint visuals and components stay untouched on reparent.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyPlayerBase : public ACharacter
{
	GENERATED_BODY()

public:
	AScrubbyPlayerBase();

	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void PawnClientRestart() override;
	virtual void OnRep_Controller() override;

	/** Returns the replicated grab/IK synchronization component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyGrabSyncComponent* GetGrabSyncComponent() const { return GrabSyncComponent; }

	/** Returns the upper-body physics and camera head-look component owned by this player base. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	UScrubbyPlayerPhysicsComponent* GetPlayerPhysicsComponent() const { return PlayerPhysicsComponent; }

	/** Convenience Blueprint check returning true only on the machine locally controlling this pawn. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Player")
	bool IsLocalPlayerPawn() const { return IsLocallyControlled(); }

protected:
	/** Replicated grab, scrub input, held-actor sync, and remote IK target component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyGrabSyncComponent> GrabSyncComponent;

	/** Manages proxy-safe upper-body physics, head mass override, camera head-look, and crouch damping. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	TObjectPtr<UScrubbyPlayerPhysicsComponent> PlayerPhysicsComponent;

	/** When true, the server automatically drops all held actors if this pawn is unpossessed (e.g., disconnect/death). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Player")
	bool bDropAllOnUnpossess = true;

	/** Blueprint hook fired once on the locally controlled client when the PlayerController is ready (safe across Seamless Travel). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnLocalPlayerReady(APlayerController* LocalController);

	/** Blueprint hook fired on Server and all Clients whenever Left or Right hand grab state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState);

	/** Blueprint hook fired on Server and all Clients whenever primary scrub input state changes. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnScrubbingChanged(bool bNewScrubbing);

	/** Blueprint hook fired on the owning client if the server rejects a grab request. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Player")
	void BP_OnGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason);

private:
	void TryDispatchLocalPlayerReady(APlayerController* LocalController);

	UFUNCTION()
	void HandleLocalPlayerReady(APlayerController* LocalController);

	UFUNCTION()
	void HandleHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState);

	UFUNCTION()
	void HandleScrubbingChanged(bool bNewScrubbing);

	UFUNCTION()
	void HandleGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason);

	bool bHasFiredLocalPlayerReady = false;
};
