// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "ScrubbyInteractionComponent.generated.h"

class AActor;
class AController;
class APawn;
class APlayerController;
class UScrubbyInputComponent;
class UScrubbySettingsSubsystem;

/** Fired on the local client whenever the focused interactable actor, label, or formatted key prompt changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnScrubbyInteractTargetChanged,
	AActor*, FocusedActor,
	FText, ActionLabel,
	FText, FormattedPromptText);

/** Fired on the local client after an interactable target successfully executes OnInteract. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyInteracted, AActor*, InteractedActor);

/** Fired on the local client whenever the aimed-at grabbable target changes (used to drive crosshair highlight). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnScrubbyGrabbableTargetChanged,
	AActor*, GrabbableActor,
	bool, bCanGrab);

/**
 * Client-local player-driven interaction detector for BP_PlayerFoundation.
 * Periodically sweeps forward from the local player camera to detect actors implementing
 * IScrubbyInteractableInterface, formats dynamic HUD key prompts via UScrubbySettingsSubsystem,
 * auto-binds to UScrubbyInputComponent::OnInteractPressed, and refreshes live on key rebinds.
 */
UCLASS(ClassGroup=(ScrubbyBoo), Blueprintable, meta=(BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyInteractionComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Maximum forward camera sweep distance (cm) to detect interactables. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction", meta = (ClampMin = "50.0", ClampMax = "1000.0"))
	float InteractionRange = 260.0f;

	/** Sphere sweep radius (cm) for forgiving aim; set to 0 for a strict line trace. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float SweepRadius = 12.0f;

	/** Interval (seconds) between local camera interaction traces (~12.5 Hz by default). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Interaction", meta = (ClampMin = "0.02", ClampMax = "0.5"))
	float TraceInterval = 0.08f;

	/** Collision channel used by the interaction trace. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

	/** Player-mappable MappingName queried for the dynamic prompt key label. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	FName InteractMappingName = TEXT("Interact");

	/** Template used to build FormattedPromptText ({Key} = bound key, {Action} = GetInteractLabel). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	FText PromptTemplate;

	/** When true, uses compact HUD key labels (e.g., "LMB", "Shift", "Space"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	bool bUseShortKeyLabels = true;

	/** When true, automatically binds to sibling UScrubbyInputComponent::OnInteractPressed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	bool bAutoBindToInputComponent = true;

	/** When true, clears focus and blocks interaction while UI overlay or Spirit/UIOnly context is active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Interaction")
	bool bDisableWhileUIOpen = true;

	// --- Events ---

	/** Fires locally whenever focused target, label, or bound key display text changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Interaction|Events")
	FOnScrubbyInteractTargetChanged OnFocusedInteractableChanged;

	/** Fires locally after TryInteract calls OnInteract on a valid target. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Interaction|Events")
	FOnScrubbyInteracted OnInteracted;

	/** Fires locally whenever aiming onto or off a grabbable actor so HUD/crosshair can react. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Interaction|Events")
	FOnScrubbyGrabbableTargetChanged OnFocusedGrabbableChanged;

	// --- Public API ---

	/** Attempts to interact with the currently focused IScrubbyInteractableInterface actor. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	bool TryInteract();

	/** Immediately performs an interaction trace and updates focus state. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	void RefreshFocusNow();

	/** Immediately traces and returns the currently aimed grabbable actor (or nullptr if none). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Interaction")
	AActor* RefreshGrabbableFocusNow();

	/** Returns the currently focused interactable actor (or nullptr if none). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	AActor* GetFocusedInteractable() const { return FocusedInteractable.Get(); }

	/** Returns the raw GetInteractLabel text for the currently focused actor. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	FText GetFocusedActionLabel() const { return CachedActionLabel; }

	/** Returns the formatted prompt text (e.g., "Press [E] to Open Equipment Rack"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	FText GetFormattedPromptText() const { return CachedFormattedPrompt; }

	/** Returns true if a valid interactable target is currently in focus. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	bool HasFocusedInteractable() const { return FocusedInteractable.IsValid(); }

	/** Returns the grabbable actor currently under the crosshair, or nullptr if none. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	AActor* GetFocusedGrabbable() const { return FocusedGrabbable.Get(); }

	/** Returns true if the crosshair is currently aimed at a grabbable actor within InteractionRange. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Interaction")
	bool IsAimingAtGrabbable() const { return FocusedGrabbable.IsValid(); }

protected:
	UFUNCTION()
	void HandleOwnerControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	UFUNCTION()
	void HandleInteractPressed();

	UFUNCTION()
	void HandleKeyBindingsChanged();

private:
	bool IsLocallyControlledPawn() const;
	APawn* GetOwnerPawn() const;
	APlayerController* GetOwnerPlayerController() const;
	UScrubbySettingsSubsystem* GetSettingsSubsystem() const;
	bool IsInteractionBlockedByInputState() const;

	void TryStartLocalInteraction();
	void StopLocalInteraction();
	void BindInputAndSettingsDelegates();
	void UnbindInputAndSettingsDelegates();
	void PerformInteractionTrace();
	void UpdateFocusedTarget(AActor* NewTarget, const FText& NewActionLabel);
	void UpdateFocusedGrabbable(AActor* NewGrabbable);
	FText BuildFormattedPrompt(const FText& ActionLabel) const;
	static bool IsActorGrabbable(AActor* CandidateActor);

	TWeakObjectPtr<AActor> FocusedInteractable;
	TWeakObjectPtr<AActor> FocusedGrabbable;
	TWeakObjectPtr<UScrubbyInputComponent> BoundInputComponent;
	TWeakObjectPtr<UScrubbySettingsSubsystem> BoundSettingsSubsystem;

	FText CachedActionLabel;
	FText CachedFormattedPrompt;
	FTimerHandle TraceTimerHandle;
	bool bControllerDelegateBound = false;
};
