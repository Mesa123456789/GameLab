// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Input/ScrubbyInputComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Systems/Input/ScrubbyInputConfigDataAsset.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyRevivalComponent.h"
#include "Systems/Settings/ScrubbySettingsSubsystem.h"
#include "Systems/Settings/ScrubbySettingsTypes.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatComponent.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatSubsystem.h"
#include "TimerManager.h"
#include "UserSettings/EnhancedInputUserSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogScrubbyInput, Log, All);

namespace ScrubbyInputConstants
{
	constexpr int32 MaxInitRetries = 10;
}

UScrubbyInputComponent::UScrubbyInputComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void UScrubbyInputComponent::BeginPlay()
{
	Super::BeginPlay();

	if (APawn* OwnerPawn = GetOwnerPawn())
	{
		if (!bControllerDelegateBound)
		{
			OwnerPawn->ReceiveControllerChangedDelegate.AddDynamic(this, &UScrubbyInputComponent::HandleOwnerControllerChanged);
			bControllerDelegateBound = true;
		}
	}

	if (bAutoInitializeOnBeginPlay)
	{
		TryInitializeInput();
	}
}

void UScrubbyInputComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RetryInitTimerHandle);
	}

	if (bControllerDelegateBound)
	{
		if (APawn* OwnerPawn = GetOwnerPawn())
		{
			OwnerPawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &UScrubbyInputComponent::HandleOwnerControllerChanged);
		}
		bControllerDelegateBound = false;
	}

	UnbindOwnerRagdollDelegate();
	UnbindOwnerSoulDetachedDelegate();
	ReleaseTransientHoldStates();
	RemoveAllConfiguredMappingContexts();

	Super::EndPlay(EndPlayReason);
}

void UScrubbyInputComponent::HandleOwnerControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (!bAutoInitializeOnBeginPlay)
	{
		return;
	}

	if (NewController && NewController->IsLocalController())
	{
		PendingInitRetries = 0;
		TryInitializeInput();
	}
	else if (!NewController)
	{
		ReleaseTransientHoldStates();
	}
}

void UScrubbyInputComponent::TryInitializeInput()
{
	if (!IsLocallyControlledPawn())
	{
		return;
	}

	if (InitializePlayerInput())
	{
		PendingInitRetries = 0;
		return;
	}

	// Client pawns can receive their InputComponent / LocalPlayer one tick after BeginPlay.
	if (PendingInitRetries < ScrubbyInputConstants::MaxInitRetries)
	{
		if (UWorld* World = GetWorld())
		{
			++PendingInitRetries;
			World->GetTimerManager().SetTimerForNextTick(this, &UScrubbyInputComponent::TryInitializeInput);
		}
	}
}

bool UScrubbyInputComponent::InitializePlayerInput()
{
	if (!IsLocallyControlledPawn())
	{
		return false;
	}

	if (!InputConfig)
	{
		UE_LOG(LogScrubbyInput, Warning, TEXT("%s: InputConfig DataAsset is not assigned on UScrubbyInputComponent."), *GetNameSafe(GetOwner()));
		return false;
	}

	APawn* OwnerPawn = GetOwnerPawn();
	UEnhancedInputComponent* EnhancedInput = OwnerPawn ? Cast<UEnhancedInputComponent>(OwnerPawn->InputComponent) : nullptr;
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = GetLocalPlayerInputSubsystem();
	if (!EnhancedInput || !InputSubsystem)
	{
		return false;
	}

	if (!bActionsBound)
	{
		BindAllActions(EnhancedInput);
		bActionsBound = true;
	}

	BindOwnerRagdollDelegate();
	BindOwnerSoulDetachedDelegate();
	RegisterAllContextsWithUserSettings(InputSubsystem);
	ApplyActiveMappingContexts();
	return true;
}

void UScrubbyInputComponent::SetInputContextMode(EScrubbyInputContextMode NewMode)
{
	if (ActiveContextMode == NewMode)
	{
		return;
	}

	ActiveContextMode = NewMode;

	if (ActiveContextMode == EScrubbyInputContextMode::UIOnly)
	{
		ReleaseTransientHoldStates();
	}

	if (IsLocallyControlledPawn())
	{
		ApplyActiveMappingContexts();
	}

	OnInputContextModeChanged.Broadcast(ActiveContextMode);
}

void UScrubbyInputComponent::SetUIMappingContextActive(bool bActive)
{
	if (bUIMappingContextActive == bActive)
	{
		return;
	}

	bUIMappingContextActive = bActive;
	if (bUIMappingContextActive)
	{
		ReleaseTransientHoldStates();
	}

	if (IsLocallyControlledPawn())
	{
		ApplyActiveMappingContexts();
	}
}

void UScrubbyInputComponent::ResetToggleStates()
{
	if (bIsSprinting)
	{
		bIsSprinting = false;
		OnSprintChanged.Broadcast(false);
	}

	if (bIsCrouching)
	{
		bIsCrouching = false;
		OnCrouchChanged.Broadcast(false);
	}
}

FKey UScrubbyInputComponent::GetBoundKeyForMapping(FName MappingName, EPlayerMappableKeySlot Slot) const
{
	if (const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem())
	{
		return Settings->GetCurrentKeyForMapping(GetOwnerPlayerController(), MappingName, Slot);
	}
	return EKeys::Invalid;
}

FText UScrubbyInputComponent::GetKeyDisplayText(FName MappingName, bool bUseShortLabels, EPlayerMappableKeySlot Slot) const
{
	if (const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem())
	{
		return Settings->GetKeyDisplayText(GetOwnerPlayerController(), MappingName, Slot, bUseShortLabels);
	}
	return UScrubbySettingsSubsystem::FormatKeyDisplayText(EKeys::Invalid, bUseShortLabels);
}

FText UScrubbyInputComponent::FormatPromptWithKey(
	FName MappingName,
	FText PromptTemplate,
	bool bUseShortLabels,
	EPlayerMappableKeySlot Slot) const
{
	FFormatNamedArguments Args;
	Args.Add(TEXT("Key"), GetKeyDisplayText(MappingName, bUseShortLabels, Slot));
	return FText::Format(PromptTemplate, Args);
}

bool UScrubbyInputComponent::IsLocallyControlledPawn() const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}

APawn* UScrubbyInputComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

APlayerController* UScrubbyInputComponent::GetOwnerPlayerController() const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	return OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
}

UEnhancedInputLocalPlayerSubsystem* UScrubbyInputComponent::GetLocalPlayerInputSubsystem() const
{
	const APlayerController* PC = GetOwnerPlayerController();
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
}

UScrubbySettingsSubsystem* UScrubbyInputComponent::GetSettingsSubsystem() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UScrubbySettingsSubsystem>() : nullptr;
}

void UScrubbyInputComponent::RegisterAllContextsWithUserSettings(UEnhancedInputLocalPlayerSubsystem* InputSubsystem)
{
	if (bContextsRegistered || !InputSubsystem || !InputConfig)
	{
		return;
	}

	if (UEnhancedInputUserSettings* UserSettings = InputSubsystem->GetUserSettings())
	{
		for (UInputMappingContext* Context : InputConfig->GetAllConfiguredMappingContexts())
		{
			if (Context)
			{
				UserSettings->RegisterInputMappingContext(Context);
			}
		}
	}

	bContextsRegistered = true;
}

void UScrubbyInputComponent::ApplyActiveMappingContexts()
{
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = GetLocalPlayerInputSubsystem();
	if (!InputSubsystem || !InputConfig)
	{
		return;
	}

	RemoveAllConfiguredMappingContexts();

	switch (ActiveContextMode)
	{
	case EScrubbyInputContextMode::Gameplay:
		if (InputConfig->GameplayMappingContext)
		{
			InputSubsystem->AddMappingContext(InputConfig->GameplayMappingContext, InputConfig->GameplayMappingPriority);
		}
		for (const TObjectPtr<UInputMappingContext>& ExtraContext : InputConfig->AdditionalDefaultContexts)
		{
			if (ExtraContext)
			{
				InputSubsystem->AddMappingContext(ExtraContext.Get(), InputConfig->AdditionalDefaultPriority);
			}
		}
		break;

	case EScrubbyInputContextMode::Spirit:
		if (InputConfig->SpiritMappingContext)
		{
			InputSubsystem->AddMappingContext(InputConfig->SpiritMappingContext, InputConfig->SpiritMappingPriority);
		}
		break;

	case EScrubbyInputContextMode::UIOnly:
		if (InputConfig->UIMappingContext)
		{
			InputSubsystem->AddMappingContext(InputConfig->UIMappingContext, InputConfig->UIMappingPriority);
		}
		break;
	}

	if (bUIMappingContextActive && ActiveContextMode != EScrubbyInputContextMode::UIOnly && InputConfig->UIMappingContext)
	{
		InputSubsystem->AddMappingContext(InputConfig->UIMappingContext, InputConfig->UIMappingPriority);
	}
}

void UScrubbyInputComponent::RemoveAllConfiguredMappingContexts()
{
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = GetLocalPlayerInputSubsystem();
	if (!InputSubsystem || !InputConfig)
	{
		return;
	}

	for (UInputMappingContext* Context : InputConfig->GetAllConfiguredMappingContexts())
	{
		if (Context)
		{
			InputSubsystem->RemoveMappingContext(Context);
		}
	}
}

void UScrubbyInputComponent::BindAllActions(UEnhancedInputComponent* EnhancedInput)
{
	if (!EnhancedInput || !InputConfig)
	{
		return;
	}

	if (InputConfig->MoveAction)
	{
		EnhancedInput->BindAction(InputConfig->MoveAction, ETriggerEvent::Triggered, this, &UScrubbyInputComponent::HandleMoveTriggered);
	}
	if (InputConfig->LookAction)
	{
		EnhancedInput->BindAction(InputConfig->LookAction, ETriggerEvent::Triggered, this, &UScrubbyInputComponent::HandleLookTriggered);
	}

	BindHoldAction(EnhancedInput, InputConfig->JumpAction, &UScrubbyInputComponent::HandleJumpStarted, &UScrubbyInputComponent::HandleJumpReleased);
	BindHoldAction(EnhancedInput, InputConfig->SprintAction, &UScrubbyInputComponent::HandleSprintStarted, &UScrubbyInputComponent::HandleSprintReleased);
	BindHoldAction(EnhancedInput, InputConfig->CrouchAction, &UScrubbyInputComponent::HandleCrouchStarted, &UScrubbyInputComponent::HandleCrouchReleased);

	BindHoldAction(EnhancedInput, InputConfig->GrabLeftAction, &UScrubbyInputComponent::HandleGrabLeftStarted, &UScrubbyInputComponent::HandleGrabLeftReleased);
	BindHoldAction(EnhancedInput, InputConfig->GrabRightAction, &UScrubbyInputComponent::HandleGrabRightStarted, &UScrubbyInputComponent::HandleGrabRightReleased);
	BindHoldAction(EnhancedInput, InputConfig->UseToolAction, &UScrubbyInputComponent::HandleUseToolStarted, &UScrubbyInputComponent::HandleUseToolReleased);

	if (InputConfig->DropAllAction)
	{
		EnhancedInput->BindAction(InputConfig->DropAllAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandleDropAllStarted);
	}
	if (InputConfig->InteractAction)
	{
		EnhancedInput->BindAction(InputConfig->InteractAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandleInteractStarted);
	}

	BindHoldAction(EnhancedInput, InputConfig->PushToTalkAction, &UScrubbyInputComponent::HandlePushToTalkStarted, &UScrubbyInputComponent::HandlePushToTalkReleased);
	if (InputConfig->ToggleMuteAction)
	{
		EnhancedInput->BindAction(InputConfig->ToggleMuteAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandleToggleMuteStarted);
	}
	BindHoldAction(EnhancedInput, InputConfig->VoiceCastAction, &UScrubbyInputComponent::HandleVoiceCastStarted, &UScrubbyInputComponent::HandleVoiceCastReleased);

	if (InputConfig->CycleSpellAction)
	{
		EnhancedInput->BindAction(InputConfig->CycleSpellAction, ETriggerEvent::Triggered, this, &UScrubbyInputComponent::HandleCycleSpellTriggered);
	}
	if (InputConfig->PuppetQTEAction)
	{
		EnhancedInput->BindAction(InputConfig->PuppetQTEAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandlePuppetQTEStarted);
	}
	if (InputConfig->PauseMenuAction)
	{
		EnhancedInput->BindAction(InputConfig->PauseMenuAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandlePauseMenuStarted);
	}
	if (InputConfig->ToggleTaskListAction)
	{
		EnhancedInput->BindAction(InputConfig->ToggleTaskListAction, ETriggerEvent::Started, this, &UScrubbyInputComponent::HandleToggleTaskListStarted);
	}
}

void UScrubbyInputComponent::BindHoldAction(
	UEnhancedInputComponent* EnhancedInput,
	UInputAction* Action,
	void (UScrubbyInputComponent::*PressedFunc)(const FInputActionValue&),
	void (UScrubbyInputComponent::*ReleasedFunc)(const FInputActionValue&))
{
	if (!EnhancedInput || !Action)
	{
		return;
	}

	EnhancedInput->BindAction(Action, ETriggerEvent::Started, this, PressedFunc);
	EnhancedInput->BindAction(Action, ETriggerEvent::Completed, this, ReleasedFunc);
	EnhancedInput->BindAction(Action, ETriggerEvent::Canceled, this, ReleasedFunc);
}

void UScrubbyInputComponent::HandleHoldActionState(bool& bStateFlag, bool bPressed, const FOnScrubbyBoolInput& Delegate)
{
	if (bStateFlag == bPressed)
	{
		return;
	}

	bStateFlag = bPressed;
	Delegate.Broadcast(bPressed);
}

void UScrubbyInputComponent::HandleToggleableActionState(
	bool& bStateFlag,
	bool bPressed,
	EScrubbyInputToggleMode Mode,
	const FOnScrubbyBoolInput& Delegate)
{
	if (Mode == EScrubbyInputToggleMode::Toggle)
	{
		if (bPressed)
		{
			bStateFlag = !bStateFlag;
			Delegate.Broadcast(bStateFlag);
		}
		return;
	}

	HandleHoldActionState(bStateFlag, bPressed, Delegate);
}

void UScrubbyInputComponent::BindOwnerRagdollDelegate()
{
	AScrubbyPlayerBase* PlayerBase = Cast<AScrubbyPlayerBase>(GetOwner());
	if (BoundPlayerBase.Get() == PlayerBase)
	{
		return;
	}

	UnbindOwnerRagdollDelegate();

	if (PlayerBase)
	{
		PlayerBase->OnRagdollStateChanged.AddUniqueDynamic(this, &UScrubbyInputComponent::HandleOwnerRagdollChanged);
		BoundPlayerBase = PlayerBase;
	}
}

void UScrubbyInputComponent::UnbindOwnerRagdollDelegate()
{
	if (AScrubbyPlayerBase* PlayerBase = BoundPlayerBase.Get())
	{
		PlayerBase->OnRagdollStateChanged.RemoveDynamic(this, &UScrubbyInputComponent::HandleOwnerRagdollChanged);
	}
	BoundPlayerBase.Reset();
}

void UScrubbyInputComponent::HandleOwnerRagdollChanged(bool bNewRagdolled)
{
	if (!bNewRagdolled)
	{
		return;
	}

	HandleHoldActionState(bIsGrabbingLeft, false, OnGrabLeftChanged);
	HandleHoldActionState(bIsGrabbingRight, false, OnGrabRightChanged);
	ResetToggleStates();
}

void UScrubbyInputComponent::BindOwnerSoulDetachedDelegate()
{
	if (bSoulDetachedDelegateBound)
	{
		return;
	}

	const APawn* OwnerPawn = GetOwnerPawn();
	UScrubbyDurabilityComponent* DurabilityComp = OwnerPawn ? OwnerPawn->FindComponentByClass<UScrubbyDurabilityComponent>() : nullptr;
	if (!DurabilityComp)
	{
		return;
	}

	DurabilityComp->OnSoulDetachedChanged.AddUniqueDynamic(this, &UScrubbyInputComponent::HandleOwnerSoulDetachedChanged);
	bSoulDetachedDelegateBound = true;

	if (DurabilityComp->IsSoulDetached())
	{
		HandleOwnerSoulDetachedChanged(true);
	}
}

void UScrubbyInputComponent::UnbindOwnerSoulDetachedDelegate()
{
	if (!bSoulDetachedDelegateBound)
	{
		return;
	}

	if (const APawn* OwnerPawn = GetOwnerPawn())
	{
		if (UScrubbyDurabilityComponent* DurabilityComp = OwnerPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			DurabilityComp->OnSoulDetachedChanged.RemoveDynamic(this, &UScrubbyInputComponent::HandleOwnerSoulDetachedChanged);
		}
	}
	bSoulDetachedDelegateBound = false;
}

void UScrubbyInputComponent::HandleOwnerSoulDetachedChanged(bool bNewSoulDetached)
{
	if (!IsLocallyControlledPawn())
	{
		return;
	}

	if (bNewSoulDetached)
	{
		ReleaseTransientHoldStates();
		SetInputContextMode(EScrubbyInputContextMode::Spirit);
	}
	else
	{
		SetInputContextMode(EScrubbyInputContextMode::Gameplay);
	}
}

void UScrubbyInputComponent::ReleaseTransientHoldStates()
{
	HandleHoldActionState(bIsJumping, false, OnJumpChanged);
	HandleHoldActionState(bIsGrabbingLeft, false, OnGrabLeftChanged);
	HandleHoldActionState(bIsGrabbingRight, false, OnGrabRightChanged);
	if (bUsingToolForRevival)
	{
		HandleUseToolReleased(FInputActionValue());
	}
	HandleHoldActionState(bIsUsingTool, false, OnUseToolChanged);

	if (bIsPushToTalkActive)
	{
		HandlePushToTalkReleased(FInputActionValue());
	}
	if (bIsVoiceCasting)
	{
		HandleVoiceCastReleased(FInputActionValue());
	}

	ResetToggleStates();
}

void UScrubbyInputComponent::HandleMoveTriggered(const FInputActionValue& Value)
{
	OnMoveInput.Broadcast(Value.Get<FVector2D>());
}

void UScrubbyInputComponent::HandleLookTriggered(const FInputActionValue& Value)
{
	FVector2D LookVector = Value.Get<FVector2D>();
	if (bApplySettingsToLook)
	{
		if (const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem())
		{
			LookVector = Settings->ApplyLookInputSettings(LookVector);
		}
	}

	OnLookInput.Broadcast(LookVector);
}

void UScrubbyInputComponent::HandleJumpStarted(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsJumping, true, OnJumpChanged);
}

void UScrubbyInputComponent::HandleJumpReleased(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsJumping, false, OnJumpChanged);
}

void UScrubbyInputComponent::HandleSprintStarted(const FInputActionValue& Value)
{
	const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
	const EScrubbyInputToggleMode Mode = Settings ? Settings->GetControlsSettings().SprintMode : EScrubbyInputToggleMode::Hold;
	HandleToggleableActionState(bIsSprinting, true, Mode, OnSprintChanged);
}

void UScrubbyInputComponent::HandleSprintReleased(const FInputActionValue& Value)
{
	const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
	const EScrubbyInputToggleMode Mode = Settings ? Settings->GetControlsSettings().SprintMode : EScrubbyInputToggleMode::Hold;
	HandleToggleableActionState(bIsSprinting, false, Mode, OnSprintChanged);
}

void UScrubbyInputComponent::HandleCrouchStarted(const FInputActionValue& Value)
{
	const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
	const EScrubbyInputToggleMode Mode = Settings ? Settings->GetControlsSettings().CrouchMode : EScrubbyInputToggleMode::Toggle;
	HandleToggleableActionState(bIsCrouching, true, Mode, OnCrouchChanged);
}

void UScrubbyInputComponent::HandleCrouchReleased(const FInputActionValue& Value)
{
	const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
	const EScrubbyInputToggleMode Mode = Settings ? Settings->GetControlsSettings().CrouchMode : EScrubbyInputToggleMode::Toggle;
	HandleToggleableActionState(bIsCrouching, false, Mode, OnCrouchChanged);
}

void UScrubbyInputComponent::HandleGrabLeftStarted(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsGrabbingLeft, true, OnGrabLeftChanged);
}

void UScrubbyInputComponent::HandleGrabLeftReleased(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsGrabbingLeft, false, OnGrabLeftChanged);
}

void UScrubbyInputComponent::HandleGrabRightStarted(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsGrabbingRight, true, OnGrabRightChanged);
}

void UScrubbyInputComponent::HandleGrabRightReleased(const FInputActionValue& Value)
{
	HandleHoldActionState(bIsGrabbingRight, false, OnGrabRightChanged);
}

void UScrubbyInputComponent::HandleUseToolStarted(const FInputActionValue& Value)
{
	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UScrubbyRevivalComponent* RevivalComp = Owner->FindComponentByClass<UScrubbyRevivalComponent>())
			{
				if (RevivalComp->TryBeginVoiceRevivalFromUseTool())
				{
					bUsingToolForRevival = true;
					return;
				}
			}
		}
	}

	HandleHoldActionState(bIsUsingTool, true, OnUseToolChanged);
}

void UScrubbyInputComponent::HandleUseToolReleased(const FInputActionValue& Value)
{
	if (bUsingToolForRevival)
	{
		bUsingToolForRevival = false;
		if (AActor* Owner = GetOwner())
		{
			if (UScrubbyRevivalComponent* RevivalComp = Owner->FindComponentByClass<UScrubbyRevivalComponent>())
			{
				RevivalComp->EndVoiceRevivalFromUseTool();
			}
		}
		return;
	}

	HandleHoldActionState(bIsUsingTool, false, OnUseToolChanged);
}

void UScrubbyInputComponent::HandleDropAllStarted(const FInputActionValue& Value)
{
	OnDropAllPressed.Broadcast();
}

void UScrubbyInputComponent::HandleInteractStarted(const FInputActionValue& Value)
{
	OnInteractPressed.Broadcast();
}

void UScrubbyInputComponent::HandlePushToTalkStarted(const FInputActionValue& Value)
{
	if (bIsPushToTalkActive)
	{
		return;
	}

	bIsPushToTalkActive = true;

	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UScrubbyVoiceChatComponent* VoiceChat = Owner->FindComponentByClass<UScrubbyVoiceChatComponent>())
			{
				VoiceChat->SetPushToTalkActive(true);
			}
		}
	}

	OnPushToTalkChanged.Broadcast(true);
}

void UScrubbyInputComponent::HandlePushToTalkReleased(const FInputActionValue& Value)
{
	if (!bIsPushToTalkActive)
	{
		return;
	}

	bIsPushToTalkActive = false;

	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UScrubbyVoiceChatComponent* VoiceChat = Owner->FindComponentByClass<UScrubbyVoiceChatComponent>())
			{
				VoiceChat->SetPushToTalkActive(false);
			}
		}
	}

	OnPushToTalkChanged.Broadcast(false);
}

void UScrubbyInputComponent::HandleToggleMuteStarted(const FInputActionValue& Value)
{
	if (bAutoRouteToCppSystems)
	{
		if (const UWorld* World = GetWorld())
		{
			if (const UGameInstance* GameInstance = World->GetGameInstance())
			{
				if (UScrubbyVoiceChatSubsystem* VoiceSubsystem = GameInstance->GetSubsystem<UScrubbyVoiceChatSubsystem>())
				{
					VoiceSubsystem->ToggleSelfMute();
				}
			}
		}
	}

	OnToggleMutePressed.Broadcast();
}

void UScrubbyInputComponent::HandleVoiceCastStarted(const FInputActionValue& Value)
{
	if (bIsVoiceCasting)
	{
		return;
	}

	bIsVoiceCasting = true;

	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UVoiceCastingComponent* VoiceCast = Owner->FindComponentByClass<UVoiceCastingComponent>())
			{
				const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
				const EVoiceCastInputMode CastMode = Settings ? Settings->GetSkillCastMode() : EVoiceCastInputMode::Voice;

				switch (CastMode)
				{
				case EVoiceCastInputMode::Voice:
					VoiceCast->BeginActiveSpellChant();
					break;

				case EVoiceCastInputMode::NoMicHold:
					VoiceCast->BeginNoMicHoldCast(VoiceCast->GetActiveEquippedSpellId());
					break;

				case EVoiceCastInputMode::NoMicTyped:
					// UI listens to OnVoiceCastChanged(true) to focus the typed incantation box.
					break;
				}
			}
		}
	}

	OnVoiceCastChanged.Broadcast(true);
}

void UScrubbyInputComponent::HandleVoiceCastReleased(const FInputActionValue& Value)
{
	if (!bIsVoiceCasting)
	{
		return;
	}

	bIsVoiceCasting = false;

	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UVoiceCastingComponent* VoiceCast = Owner->FindComponentByClass<UVoiceCastingComponent>())
			{
				const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem();
				const EVoiceCastInputMode CastMode = Settings ? Settings->GetSkillCastMode() : EVoiceCastInputMode::Voice;

				switch (CastMode)
				{
				case EVoiceCastInputMode::Voice:
					VoiceCast->EndChant(true);
					break;

				case EVoiceCastInputMode::NoMicHold:
					VoiceCast->EndNoMicHoldCast();
					break;

				case EVoiceCastInputMode::NoMicTyped:
					break;
				}
			}
		}
	}

	OnVoiceCastChanged.Broadcast(false);
}

void UScrubbyInputComponent::HandleCycleSpellTriggered(const FInputActionValue& Value)
{
	const float AxisValue = Value.Get<float>();
	if (FMath::IsNearlyZero(AxisValue))
	{
		return;
	}

	if (bAutoRouteToCppSystems)
	{
		if (AActor* Owner = GetOwner())
		{
			if (UVoiceCastingComponent* VoiceCast = Owner->FindComponentByClass<UVoiceCastingComponent>())
			{
				VoiceCast->CycleEquippedSpell(AxisValue > 0.0f ? 1 : -1);
			}
		}
	}

	OnCycleSpellInput.Broadcast(AxisValue);
}

void UScrubbyInputComponent::HandlePuppetQTEStarted(const FInputActionValue& Value)
{
	if (bAutoRouteToCppSystems)
	{
		if (AScrubbyPlayerBase* PlayerBase = Cast<AScrubbyPlayerBase>(GetOwner()))
		{
			PlayerBase->SubmitPuppetSkillCheckInput();
		}
	}

	OnPuppetQTEPressed.Broadcast();
}

void UScrubbyInputComponent::HandlePauseMenuStarted(const FInputActionValue& Value)
{
	OnPauseMenuPressed.Broadcast();
}

void UScrubbyInputComponent::HandleToggleTaskListStarted(const FInputActionValue& Value)
{
	OnToggleTaskListPressed.Broadcast();
}
