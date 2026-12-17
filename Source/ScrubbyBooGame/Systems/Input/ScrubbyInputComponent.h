// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "Systems/Input/ScrubbyInputTypes.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "ScrubbyInputComponent.generated.h"

class AController;
class APawn;
class APlayerController;
class AScrubbyPlayerBase;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
class UScrubbyInputConfigDataAsset;
class UScrubbySettingsSubsystem;
enum class EScrubbyInputToggleMode : uint8;
struct FInputActionValue;

/**
 * Client-local modular Enhanced Input component for BP_PlayerFoundation (and any player Pawn).
 * Binds UScrubbyInputConfigDataAsset actions only on the locally controlled pawn, registers all
 * Mapping Contexts with UEnhancedInputUserSettings for key rebinding, scales/routes inputs to
 * Settings/VoiceChat/VoiceCasting/PuppetQTE systems, and broadcasts clean Blueprint delegates.
 */
UCLASS(ClassGroup=(ScrubbyBoo), Blueprintable, meta=(BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyInputComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyInputComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Shared Input Config DataAsset defining Mapping Contexts and Input Actions. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Input")
	TObjectPtr<UScrubbyInputConfigDataAsset> InputConfig;

	/** When true, automatically initializes Enhanced Input bindings and Mapping Contexts on BeginPlay / controller possession. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Input")
	bool bAutoInitializeOnBeginPlay = true;

	/** When true, automatically routes PushToTalk, ToggleMute, VoiceCast, CycleSpell, and PuppetQTE to C++ components/subsystems. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Input")
	bool bAutoRouteToCppSystems = true;

	/** When true, Look input is scaled and inverted through UScrubbySettingsSubsystem::ApplyLookInputSettings before broadcasting OnLookInput. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Input")
	bool bApplySettingsToLook = true;

	/** Legacy reach toggle retained for Blueprint compatibility (Grab uses direct Hold input). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ScrubbyBoo|Input")
	bool bAutoTriggerEmptyReach = false;

	// --- Movement & Camera Events ---

	/** Fires continuously while Move input is triggered (X = Right/Left, Y = Forward/Backward). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyMoveInput OnMoveInput;

	/** Fires continuously while Look input is triggered (already scaled/inverted when bApplySettingsToLook is true). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyLookInput OnLookInput;

	/** Fires true on Jump press and false on release/cancel. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnJumpChanged;

	/** Fires when Sprint state changes (honoring Settings Hold vs Toggle mode). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnSprintChanged;

	/** Fires when Crouch state changes (honoring Settings Hold vs Toggle mode). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnCrouchChanged;

	// --- Hands, Grab & Interaction Events ---

	/** Fires true when Left Grab starts and false when released/canceled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnGrabLeftChanged;

	/** Fires true when Right Grab starts and false when released/canceled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnGrabRightChanged;

	/** Fires true when Use Tool / Scrub starts and false when released/canceled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnUseToolChanged;

	/** Fires once when Drop All is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnDropAllPressed;

	/** Fires once when Interact is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnInteractPressed;

	// --- Voice Chat & Voice Casting Events ---

	/** Fires true when Push-to-Talk is pressed and false when released/canceled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnPushToTalkChanged;

	/** Fires once when Toggle Self-Mute is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnToggleMutePressed;

	/** Fires true when Voice Cast / Skill Cast starts and false when released/canceled. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyBoolInput OnVoiceCastChanged;

	/** Fires when Cycle Spell triggers (positive = next slot, negative = previous slot). */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyAxisInput OnCycleSpellInput;

	// --- Survival & UI Events ---

	/** Fires once when Puppet Tug-of-War QTE is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnPuppetQTEPressed;

	/** Fires once when Pause / Settings menu is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnPauseMenuPressed;

	/** Fires once when Toggle Task Checklist is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyTriggerInput OnToggleTaskListPressed;

	/** Fires locally whenever the active input context mode changes. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Input|Events")
	FOnScrubbyInputContextChanged OnInputContextModeChanged;

	// --- Public API ---

	/**
	 * Idempotently binds Enhanced Input actions on the owner's InputComponent and applies/registers
	 * Mapping Contexts on the local player's Enhanced Input subsystem. Safe to call multiple times.
	 */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Input")
	bool InitializePlayerInput();

	/** Switches between Gameplay, Spirit (Soul-Detached), and UIOnly Mapping Contexts locally. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Input")
	void SetInputContextMode(EScrubbyInputContextMode NewMode);

	/** Adds or removes UIMappingContext on top of the active Gameplay/Spirit context (e.g., Pause/Settings overlay). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Input")
	void SetUIMappingContextActive(bool bActive);

	/** Returns the currently active input context mode on this local pawn. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input")
	EScrubbyInputContextMode GetActiveInputContextMode() const { return ActiveContextMode; }

	/** Returns true when UIMappingContext overlay is currently active. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input")
	bool IsUIMappingContextActive() const { return bUIMappingContextActive; }

	/** Returns true if Sprint is currently active (works for both Hold and Toggle modes). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input")
	bool IsSprintActive() const { return bIsSprinting; }

	/** Returns true if Crouch is currently active (works for both Hold and Toggle modes). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input")
	bool IsCrouchActive() const { return bIsCrouching; }

	/** Resets active Sprint/Crouch toggle states to false (useful on ragdoll, death, or menu open). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Input")
	void ResetToggleStates();

	// --- Dynamic HUD Key Prompts ---

	/** Returns the currently bound FKey for a player-mappable MappingName (e.g., "Interact", "GrabLeft"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input|Prompts")
	FKey GetBoundKeyForMapping(
		FName MappingName,
		EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First) const;

	/** Returns a compact or full display label for MappingName's current key (e.g., "E", "LMB", "Shift"). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input|Prompts")
	FText GetKeyDisplayText(
		FName MappingName,
		bool bUseShortLabels = true,
		EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First) const;

	/**
	 * Formats PromptTemplate replacing {Key} with MappingName's live bound key label.
	 * Example: PromptTemplate = "Press [{Key}] to Interact" -> "Press [E] to Interact".
	 */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Input|Prompts")
	FText FormatPromptWithKey(
		FName MappingName,
		FText PromptTemplate,
		bool bUseShortLabels = true,
		EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First) const;

protected:
	/** Retries local input initialization when Pawn possession or InputComponent setup completes asynchronously on clients. */
	UFUNCTION()
	void HandleOwnerControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	void TryInitializeInput();

private:
	bool IsLocallyControlledPawn() const;
	APawn* GetOwnerPawn() const;
	APlayerController* GetOwnerPlayerController() const;
	UEnhancedInputLocalPlayerSubsystem* GetLocalPlayerInputSubsystem() const;
	UScrubbySettingsSubsystem* GetSettingsSubsystem() const;

	void RegisterAllContextsWithUserSettings(UEnhancedInputLocalPlayerSubsystem* InputSubsystem);
	void ApplyActiveMappingContexts();
	void RemoveAllConfiguredMappingContexts();
	void BindAllActions(UEnhancedInputComponent* EnhancedInput);

	void BindHoldAction(
		UEnhancedInputComponent* EnhancedInput,
		UInputAction* Action,
		void (UScrubbyInputComponent::*PressedFunc)(const FInputActionValue&),
		void (UScrubbyInputComponent::*ReleasedFunc)(const FInputActionValue&));

	void HandleHoldActionState(bool& bStateFlag, bool bPressed, const FOnScrubbyBoolInput& Delegate);
	void HandleToggleableActionState(bool& bStateFlag, bool bPressed, EScrubbyInputToggleMode Mode, const FOnScrubbyBoolInput& Delegate);
	void ReleaseTransientHoldStates();

	UFUNCTION()
	void HandleOwnerRagdollChanged(bool bNewRagdolled);

	void BindOwnerRagdollDelegate();
	void UnbindOwnerRagdollDelegate();

	UFUNCTION()
	void HandleOwnerSoulDetachedChanged(bool bNewSoulDetached);

	void BindOwnerSoulDetachedDelegate();
	void UnbindOwnerSoulDetachedDelegate();
	bool bSoulDetachedDelegateBound = false;

	// Enhanced Input callbacks
	void HandleMoveTriggered(const FInputActionValue& Value);
	void HandleLookTriggered(const FInputActionValue& Value);

	void HandleJumpStarted(const FInputActionValue& Value);
	void HandleJumpReleased(const FInputActionValue& Value);

	void HandleSprintStarted(const FInputActionValue& Value);
	void HandleSprintReleased(const FInputActionValue& Value);

	void HandleCrouchStarted(const FInputActionValue& Value);
	void HandleCrouchReleased(const FInputActionValue& Value);

	void HandleGrabLeftStarted(const FInputActionValue& Value);
	void HandleGrabLeftReleased(const FInputActionValue& Value);

	void HandleGrabRightStarted(const FInputActionValue& Value);
	void HandleGrabRightReleased(const FInputActionValue& Value);

	void HandleUseToolStarted(const FInputActionValue& Value);
	void HandleUseToolReleased(const FInputActionValue& Value);

	void HandleDropAllStarted(const FInputActionValue& Value);
	void HandleInteractStarted(const FInputActionValue& Value);

	void HandlePushToTalkStarted(const FInputActionValue& Value);
	void HandlePushToTalkReleased(const FInputActionValue& Value);

	void HandleToggleMuteStarted(const FInputActionValue& Value);

	void HandleVoiceCastStarted(const FInputActionValue& Value);
	void HandleVoiceCastReleased(const FInputActionValue& Value);

	void HandleCycleSpellTriggered(const FInputActionValue& Value);
	void HandlePuppetQTEStarted(const FInputActionValue& Value);
	void HandlePauseMenuStarted(const FInputActionValue& Value);
	void HandleToggleTaskListStarted(const FInputActionValue& Value);

	EScrubbyInputContextMode ActiveContextMode = EScrubbyInputContextMode::Gameplay;
	bool bUIMappingContextActive = false;
	bool bActionsBound = false;
	bool bContextsRegistered = false;
	bool bControllerDelegateBound = false;
	int32 PendingInitRetries = 0;
	FTimerHandle RetryInitTimerHandle;

	// Tracked local input states for clean Started -> Completed/Canceled pairing
	bool bIsJumping = false;
	bool bIsSprinting = false;
	bool bIsCrouching = false;
	bool bIsGrabbingLeft = false;
	bool bIsGrabbingRight = false;
	bool bIsUsingTool = false;
	bool bUsingToolForRevival = false;
	bool bIsPushToTalkActive = false;
	bool bIsVoiceCasting = false;

	TWeakObjectPtr<AScrubbyPlayerBase> BoundPlayerBase;
};
