// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Input/ScrubbyInteractionComponent.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "Shared/ScrubbyInteractableInterface.h"
#include "Shared/ScrubbyMultiplayerTypes.h"
#include "Systems/Cleaning/ScrubbyCleanableComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Input/ScrubbyInputComponent.h"
#include "Systems/Input/ScrubbyInputTypes.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Settings/ScrubbySettingsSubsystem.h"
#include "TimerManager.h"
#include "UserSettings/EnhancedInputUserSettings.h"

UScrubbyInteractionComponent::UScrubbyInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
	PromptTemplate = NSLOCTEXT("ScrubbyInteraction", "DefaultPromptTemplate", "Press [{Key}] to {Action}");
}

void UScrubbyInteractionComponent::BeginPlay()
{
	Super::BeginPlay();

	if (APawn* OwnerPawn = GetOwnerPawn())
	{
		if (!bControllerDelegateBound)
		{
			OwnerPawn->ReceiveControllerChangedDelegate.AddDynamic(this, &UScrubbyInteractionComponent::HandleOwnerControllerChanged);
			bControllerDelegateBound = true;
		}
	}

	TryStartLocalInteraction();
}

void UScrubbyInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLocalInteraction();

	if (bControllerDelegateBound)
	{
		if (APawn* OwnerPawn = GetOwnerPawn())
		{
			OwnerPawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &UScrubbyInteractionComponent::HandleOwnerControllerChanged);
		}
		bControllerDelegateBound = false;
	}

	Super::EndPlay(EndPlayReason);
}

void UScrubbyInteractionComponent::HandleOwnerControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (NewController && NewController->IsLocalController())
	{
		TryStartLocalInteraction();
	}
	else
	{
		StopLocalInteraction();
	}
}

void UScrubbyInteractionComponent::HandleInteractPressed()
{
	TryInteract();
}

void UScrubbyInteractionComponent::HandleKeyBindingsChanged()
{
	AActor* CurrentTarget = FocusedInteractable.Get();
	if (!CurrentTarget)
	{
		return;
	}

	const FText NewFormattedPrompt = BuildFormattedPrompt(CachedActionLabel);
	if (!NewFormattedPrompt.EqualTo(CachedFormattedPrompt))
	{
		CachedFormattedPrompt = NewFormattedPrompt;
		OnFocusedInteractableChanged.Broadcast(CurrentTarget, CachedActionLabel, CachedFormattedPrompt);
	}
}

bool UScrubbyInteractionComponent::TryInteract()
{
	if (!IsLocallyControlledPawn() || IsInteractionBlockedByInputState())
	{
		return false;
	}

	RefreshFocusNow();

	AActor* Target = FocusedInteractable.Get();
	APlayerController* PC = GetOwnerPlayerController();
	if (!Target || !PC || !Target->GetClass()->ImplementsInterface(UScrubbyInteractableInterface::StaticClass()))
	{
		return false;
	}

	if (!IScrubbyInteractableInterface::Execute_CanInteract(Target, PC))
	{
		UpdateFocusedTarget(nullptr, FText::GetEmpty());
		return false;
	}

	IScrubbyInteractableInterface::Execute_OnInteract(Target, PC);
	OnInteracted.Broadcast(Target);
	RefreshFocusNow();
	return true;
}

void UScrubbyInteractionComponent::RefreshFocusNow()
{
	PerformInteractionTrace();
}

AActor* UScrubbyInteractionComponent::RefreshGrabbableFocusNow()
{
	PerformInteractionTrace();
	return FocusedGrabbable.Get();
}

bool UScrubbyInteractionComponent::IsLocallyControlledPawn() const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}

APawn* UScrubbyInteractionComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

APlayerController* UScrubbyInteractionComponent::GetOwnerPlayerController() const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	return OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
}

UScrubbySettingsSubsystem* UScrubbyInteractionComponent::GetSettingsSubsystem() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UScrubbySettingsSubsystem>() : nullptr;
}

bool UScrubbyInteractionComponent::IsInteractionBlockedByInputState() const
{
	if (const AActor* OwnerActor = GetOwner())
	{
		if (const UScrubbyDurabilityComponent* DurComp = OwnerActor->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			if (DurComp->IsSoulDetached())
			{
				return true;
			}
		}
	}

	if (!bDisableWhileUIOpen)
	{
		return false;
	}

	const UScrubbyInputComponent* InputComp = BoundInputComponent.IsValid()
		? BoundInputComponent.Get()
		: (GetOwner() ? GetOwner()->FindComponentByClass<UScrubbyInputComponent>() : nullptr);

	if (!InputComp)
	{
		return false;
	}

	return InputComp->IsUIMappingContextActive()
		|| InputComp->GetActiveInputContextMode() != EScrubbyInputContextMode::Gameplay;
}

void UScrubbyInteractionComponent::TryStartLocalInteraction()
{
	if (!IsLocallyControlledPawn())
	{
		return;
	}

	BindInputAndSettingsDelegates();

	if (UWorld* World = GetWorld())
	{
		if (!World->GetTimerManager().IsTimerActive(TraceTimerHandle))
		{
			World->GetTimerManager().SetTimer(
				TraceTimerHandle,
				this,
				&UScrubbyInteractionComponent::PerformInteractionTrace,
				FMath::Max(TraceInterval, 0.02f),
				true);
		}
	}

	PerformInteractionTrace();
}

void UScrubbyInteractionComponent::StopLocalInteraction()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TraceTimerHandle);
	}

	UnbindInputAndSettingsDelegates();
	UpdateFocusedTarget(nullptr, FText::GetEmpty());
	UpdateFocusedGrabbable(nullptr);
}

void UScrubbyInteractionComponent::BindInputAndSettingsDelegates()
{
	if (bAutoBindToInputComponent && !BoundInputComponent.IsValid())
	{
		if (AActor* Owner = GetOwner())
		{
			if (UScrubbyInputComponent* InputComp = Owner->FindComponentByClass<UScrubbyInputComponent>())
			{
				InputComp->OnInteractPressed.AddUniqueDynamic(this, &UScrubbyInteractionComponent::HandleInteractPressed);
				BoundInputComponent = InputComp;
			}
		}
	}

	if (!BoundSettingsSubsystem.IsValid())
	{
		if (UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem())
		{
			Settings->OnKeyBindingsChanged.AddUniqueDynamic(this, &UScrubbyInteractionComponent::HandleKeyBindingsChanged);
			BoundSettingsSubsystem = Settings;
		}
	}
}

void UScrubbyInteractionComponent::UnbindInputAndSettingsDelegates()
{
	if (UScrubbyInputComponent* InputComp = BoundInputComponent.Get())
	{
		InputComp->OnInteractPressed.RemoveDynamic(this, &UScrubbyInteractionComponent::HandleInteractPressed);
	}
	BoundInputComponent.Reset();

	if (UScrubbySettingsSubsystem* Settings = BoundSettingsSubsystem.Get())
	{
		Settings->OnKeyBindingsChanged.RemoveDynamic(this, &UScrubbyInteractionComponent::HandleKeyBindingsChanged);
	}
	BoundSettingsSubsystem.Reset();
}

void UScrubbyInteractionComponent::PerformInteractionTrace()
{
	if (!IsLocallyControlledPawn())
	{
		StopLocalInteraction();
		return;
	}

	BindInputAndSettingsDelegates();

	if (IsInteractionBlockedByInputState())
	{
		UpdateFocusedTarget(nullptr, FText::GetEmpty());
		UpdateFocusedGrabbable(nullptr);
		return;
	}

	APlayerController* PC = GetOwnerPlayerController();
	UWorld* World = GetWorld();
	if (!PC || !World)
	{
		UpdateFocusedTarget(nullptr, FText::GetEmpty());
		UpdateFocusedGrabbable(nullptr);
		return;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

	const FVector TraceStart = ViewLocation;
	const FVector TraceEnd = TraceStart + (ViewRotation.Vector() * InteractionRange);

	UScrubbyGrabSyncComponent* GrabSync = GetOwner()
		? GetOwner()->FindComponentByClass<UScrubbyGrabSyncComponent>()
		: nullptr;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyInteractionTrace), false);
	if (const AActor* Owner = GetOwner())
	{
		QueryParams.AddIgnoredActor(Owner);
	}
	if (GrabSync)
	{
		if (AActor* LeftHeld = GrabSync->GetHeldActor(EScrubbyHandSide::Left))
		{
			QueryParams.AddIgnoredActor(LeftHeld);
		}
		if (AActor* RightHeld = GrabSync->GetHeldActor(EScrubbyHandSide::Right))
		{
			QueryParams.AddIgnoredActor(RightHeld);
		}
	}

	FHitResult HitResult;
	const bool bHasHit = (SweepRadius > KINDA_SMALL_NUMBER)
		? World->SweepSingleByChannel(HitResult, TraceStart, TraceEnd, FQuat::Identity, TraceChannel, FCollisionShape::MakeSphere(SweepRadius), QueryParams)
		: World->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, TraceChannel, QueryParams);

	AActor* HitActor = bHasHit ? HitResult.GetActor() : nullptr;
	const bool bBothHandsFull = GrabSync
		&& GrabSync->IsHandHolding(EScrubbyHandSide::Left)
		&& GrabSync->IsHandHolding(EScrubbyHandSide::Right);

	AActor* NewGrabbable = nullptr;
	if (!bBothHandsFull
		&& HitActor
		&& IsActorGrabbable(HitActor)
		&& (!GrabSync || GrabSync->CanLocallyGrabActor(HitActor)))
	{
		NewGrabbable = HitActor;
	}
	UpdateFocusedGrabbable(NewGrabbable);

	if (HitActor && HitActor->GetClass()->ImplementsInterface(UScrubbyInteractableInterface::StaticClass()))
	{
		if (IScrubbyInteractableInterface::Execute_CanInteract(HitActor, PC))
		{
			FText Label = IScrubbyInteractableInterface::Execute_GetInteractLabel(HitActor, PC);
			if (Label.IsEmpty())
			{
				Label = NSLOCTEXT("ScrubbyInteraction", "DefaultActionLabel", "Interact");
			}
			UpdateFocusedTarget(HitActor, Label);
			return;
		}
	}

	UpdateFocusedTarget(nullptr, FText::GetEmpty());
}

void UScrubbyInteractionComponent::UpdateFocusedTarget(AActor* NewTarget, const FText& NewActionLabel)
{
	const FText NewFormattedPrompt = NewTarget ? BuildFormattedPrompt(NewActionLabel) : FText::GetEmpty();

	const bool bChanged =
		FocusedInteractable.Get() != NewTarget
		|| !CachedActionLabel.EqualTo(NewActionLabel)
		|| !CachedFormattedPrompt.EqualTo(NewFormattedPrompt);

	if (!bChanged)
	{
		return;
	}

	FocusedInteractable = NewTarget;
	CachedActionLabel = NewActionLabel;
	CachedFormattedPrompt = NewFormattedPrompt;

	OnFocusedInteractableChanged.Broadcast(NewTarget, CachedActionLabel, CachedFormattedPrompt);
}

FText UScrubbyInteractionComponent::BuildFormattedPrompt(const FText& ActionLabel) const
{
	FText KeyLabel = UScrubbySettingsSubsystem::FormatKeyDisplayText(EKeys::Invalid, bUseShortKeyLabels);
	if (const UScrubbySettingsSubsystem* Settings = GetSettingsSubsystem())
	{
		KeyLabel = Settings->GetKeyDisplayText(GetOwnerPlayerController(), InteractMappingName, EPlayerMappableKeySlot::First, bUseShortKeyLabels);
	}

	FFormatNamedArguments Args;
	Args.Add(TEXT("Key"), KeyLabel);
	Args.Add(TEXT("Action"), ActionLabel);
	return FText::Format(PromptTemplate, Args);
}

void UScrubbyInteractionComponent::UpdateFocusedGrabbable(AActor* NewGrabbable)
{
	const bool bStateMatches =
		FocusedGrabbable.Get() == NewGrabbable
		&& (NewGrabbable != nullptr || FocusedGrabbable.IsExplicitlyNull());

	if (bStateMatches)
	{
		return;
	}

	FocusedGrabbable = NewGrabbable;
	OnFocusedGrabbableChanged.Broadcast(NewGrabbable, NewGrabbable != nullptr);
}

bool UScrubbyInteractionComponent::IsActorGrabbable(AActor* CandidateActor)
{
	if (!IsValid(CandidateActor))
	{
		return false;
	}

	if (CandidateActor->GetClass()->ImplementsInterface(UScrubbyGrabbableInterface::StaticClass()))
	{
		return true;
	}

	TInlineComponentArray<UActorComponent*> Components;
	CandidateActor->GetComponents(Components);
	for (const UActorComponent* Component : Components)
	{
		if (!IsValid(Component))
		{
			continue;
		}

		if (Component->GetClass()->ImplementsInterface(UScrubbyGrabbableInterface::StaticClass()))
		{
			return true;
		}

		if (const UScrubbyCleanableComponent* Cleanable = Cast<UScrubbyCleanableComponent>(Component))
		{
			if (Cleanable->GetDirtType() == EScrubbyDirtType::Garbage && !Cleanable->IsCompleted())
			{
				return true;
			}
		}

		if (const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			if (Primitive->IsSimulatingPhysics())
			{
				return true;
			}
		}
	}

	return false;
}
