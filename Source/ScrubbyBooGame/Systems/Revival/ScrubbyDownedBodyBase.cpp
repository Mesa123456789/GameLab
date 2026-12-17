// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyDownedBodyBase.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyRitualItemBase.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

AScrubbyDownedBodyBase::AScrubbyDownedBodyBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(60.0f);
	SetMinNetUpdateFrequency(10.0f);

	RagdollMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RagdollMesh"));
	SetRootComponent(RagdollMesh);
	ConfigureRagdollPhysics();

	RevivalTrigger = CreateDefaultSubobject<USphereComponent>(TEXT("RevivalTrigger"));
	RevivalTrigger->SetupAttachment(RagdollMesh);
	RevivalTrigger->SetSphereRadius(140.0f);
	RevivalTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RevivalTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	RevivalTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void AScrubbyDownedBodyBase::BeginPlay()
{
	Super::BeginPlay();

	if (IsValid(OwningPawn) && !bAppearanceApplied)
	{
		ApplyAppearanceFromOwningPawn();
	}
	else if (RagdollMesh && RagdollMesh->GetSkeletalMeshAsset())
	{
		if (bIsCarried)
		{
			ApplyCarriedRagdollState(true);
		}
		else
		{
			ConfigureRagdollPhysics();
		}
	}
}

void AScrubbyDownedBodyBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsCarried)
	{
		TryApplyCarryOffsetToAttachParent();
	}
	else if (RevivalTrigger)
	{
		RevivalTrigger->SetWorldLocation(GetBodyWorldLocation());
	}
}

void AScrubbyDownedBodyBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyDownedBodyBase, OwningPawn);
	DOREPLIFETIME(AScrubbyDownedBodyBase, OwningPlayerState);
	DOREPLIFETIME(AScrubbyDownedBodyBase, RevivalProgress);
	DOREPLIFETIME(AScrubbyDownedBodyBase, bIsBeingRevived);
	DOREPLIFETIME(AScrubbyDownedBodyBase, bIsCarried);
}

void AScrubbyDownedBodyBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearHolderTickPrerequisite();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevivalTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyDownedBodyBase::ServerInitializeForPlayer(APawn* InOwningPawn)
{
	if (!HasAuthority() || !IsValid(InOwningPawn))
	{
		return;
	}

	OwningPawn = InOwningPawn;
	OwningPlayerState = InOwningPawn->GetPlayerState();
	OnRep_OwningPawn();
}

void AScrubbyDownedBodyBase::OnRep_OwningPawn()
{
	ApplyAppearanceFromOwningPawn();
}

void AScrubbyDownedBodyBase::ApplyAppearanceFromOwningPawn()
{
	if (bAppearanceApplied || !RagdollMesh || !IsValid(OwningPawn))
	{
		return;
	}

	const ACharacter* OwnerChar = Cast<ACharacter>(OwningPawn);
	USkeletalMeshComponent* SourceMesh = OwnerChar ? OwnerChar->GetMesh() : OwningPawn->FindComponentByClass<USkeletalMeshComponent>();
	if (!SourceMesh || !SourceMesh->GetSkeletalMeshAsset())
	{
		return;
	}

	RagdollMesh->SetSimulatePhysics(false);
	RagdollMesh->SetAllBodiesSimulatePhysics(false);
	RagdollMesh->SetUsingAbsoluteLocation(false);
	RagdollMesh->SetUsingAbsoluteRotation(false);

	RagdollMesh->SetSkeletalMeshAsset(SourceMesh->GetSkeletalMeshAsset());
	if (SourceMesh->GetPhysicsAsset())
	{
		RagdollMesh->SetPhysicsAsset(SourceMesh->GetPhysicsAsset(), true);
	}
	const int32 NumMaterials = SourceMesh->GetNumMaterials();
	for (int32 MatIdx = 0; MatIdx < NumMaterials; ++MatIdx)
	{
		RagdollMesh->SetMaterial(MatIdx, SourceMesh->GetMaterial(MatIdx));
	}

	if (!bIsCarried)
	{
		SetActorTransform(SourceMesh->GetComponentTransform(), false, nullptr, ETeleportType::TeleportPhysics);
		RagdollMesh->SetLeaderPoseComponent(SourceMesh, true);
		RagdollMesh->RefreshBoneTransforms();
		RagdollMesh->SetLeaderPoseComponent(nullptr);
	}

	if (bIsCarried)
	{
		ApplyCarriedRagdollState(true);
	}
	else
	{
		ConfigureRagdollPhysics();
	}
	bAppearanceApplied = true;
}

void AScrubbyDownedBodyBase::ConfigureRagdollPhysics()
{
	if (!RagdollMesh)
	{
		return;
	}

	RagdollMesh->SetUsingAbsoluteLocation(false);
	RagdollMesh->SetUsingAbsoluteRotation(false);
	RagdollMesh->SetCollisionProfileName(TEXT("Ragdoll"));
	RagdollMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	RagdollMesh->SetCollisionObjectType(ECC_PhysicsBody);
	RagdollMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RagdollMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	RagdollMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	RagdollMesh->SetHiddenInGame(false);
	RagdollMesh->SetVisibility(true);
	RagdollMesh->SetEnableGravity(true);
	RagdollMesh->bPauseAnims = true;
	RagdollMesh->bAlwaysCreatePhysicsState = true;

	if (RagdollMesh->GetSkeletalMeshAsset())
	{
		RagdollMesh->SetAllBodiesSimulatePhysics(true);
		RagdollMesh->SetSimulatePhysics(true);
		RagdollMesh->WakeAllRigidBodies();
	}
}

void AScrubbyDownedBodyBase::ApplyCarriedRagdollState(bool bNewCarried)
{
	if (!RagdollMesh)
	{
		return;
	}

	if (bNewCarried)
	{
		RagdollMesh->SetAllBodiesSimulatePhysics(false);
		RagdollMesh->SetSimulatePhysics(false);
		RagdollMesh->SetUsingAbsoluteLocation(false);
		RagdollMesh->SetUsingAbsoluteRotation(false);
		RagdollMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		RagdollMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		RagdollMesh->SetHiddenInGame(false);
		RagdollMesh->SetVisibility(true);

		if (CarriedPoseAnimation)
		{
			RagdollMesh->bPauseAnims = false;
			RagdollMesh->PlayAnimation(CarriedPoseAnimation, true);
		}
		else
		{
			RagdollMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			RagdollMesh->SetAnimation(nullptr);
			RagdollMesh->InitAnim(true);
			RagdollMesh->bPauseAnims = true;
		}

		RagdollMesh->RefreshBoneTransforms();
		RagdollMesh->UpdateBounds();

		LastAppliedCarryAttachParent.Reset();
		TryApplyCarryOffsetToAttachParent();
	}
	else
	{
		ClearHolderTickPrerequisite();
		LastAppliedCarryAttachParent.Reset();
		if (GetAttachParentActor() != nullptr || RagdollMesh->GetAttachParent() != nullptr)
		{
			DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}

		RagdollMesh->Stop();
		RagdollMesh->bPauseAnims = true;
		ConfigureRagdollPhysics();
	}
}

void AScrubbyDownedBodyBase::TryApplyCarryOffsetToAttachParent()
{
	if (!bIsCarried || !RagdollMesh)
	{
		ClearHolderTickPrerequisite();
		LastAppliedCarryAttachParent.Reset();
		return;
	}

	USceneComponent* CurrentParent = RagdollMesh->GetAttachParent();
	if (!IsValid(CurrentParent))
	{
		ClearHolderTickPrerequisite();
		LastAppliedCarryAttachParent.Reset();
		return;
	}

	if (bKeepUprightWhileCarried)
	{
		if (LastAppliedCarryAttachParent.Get() != CurrentParent)
		{
			ClearHolderTickPrerequisite();
			if (const AActor* HolderActor = CurrentParent->GetOwner())
			{
				if (UScrubbyGrabSyncComponent* HolderGrabSync = HolderActor->FindComponentByClass<UScrubbyGrabSyncComponent>())
				{
					HolderGrabSync->AddTickPrerequisiteActor(this);
					RegisteredHolderGrabSync = HolderGrabSync;
				}
			}
			LastAppliedCarryAttachParent = CurrentParent;
		}

		const FTransform ParentTM = CurrentParent->GetComponentTransform();
		const FVector ParentWorldLoc = ParentTM.GetLocation();
		const FRotator YawOnlyRot(0.0f, ParentTM.Rotator().Yaw, 0.0f);
		const FVector DesiredWorldLoc = ParentWorldLoc + YawOnlyRot.RotateVector(CarriedMeshOffset);
		const FRotator DesiredWorldRot = (YawOnlyRot.Quaternion() * CarriedMeshRotationOffset.Quaternion()).Rotator();
		RagdollMesh->SetWorldLocationAndRotation(DesiredWorldLoc, DesiredWorldRot, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}

	if (LastAppliedCarryAttachParent.Get() == CurrentParent)
	{
		return;
	}

	RagdollMesh->SetRelativeLocationAndRotation(CarriedMeshOffset, CarriedMeshRotationOffset, false, nullptr, ETeleportType::TeleportPhysics);
	LastAppliedCarryAttachParent = CurrentParent;
}

void AScrubbyDownedBodyBase::ClearHolderTickPrerequisite()
{
	if (UScrubbyGrabSyncComponent* HolderGrabSync = RegisteredHolderGrabSync.Get())
	{
		HolderGrabSync->RemoveTickPrerequisiteActor(this);
	}
	RegisteredHolderGrabSync.Reset();
}

FVector AScrubbyDownedBodyBase::GetBodyWorldLocation() const
{
	if (RagdollMesh && !PelvisBoneName.IsNone() && RagdollMesh->DoesSocketExist(PelvisBoneName))
	{
		return RagdollMesh->GetSocketLocation(PelvisBoneName);
	}

	return RagdollMesh ? RagdollMesh->GetComponentLocation() : GetActorLocation();
}

bool AScrubbyDownedBodyBase::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::GenericCameraHold;
	if (!IsValid(GrabberPawn) || GrabberPawn == OwningPawn)
	{
		return false;
	}

	if (const UScrubbyDurabilityComponent* GrabberDurability = GrabberPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (GrabberDurability->IsSoulDetached())
		{
			return false;
		}
	}

	return true;
}

void AScrubbyDownedBodyBase::OnServerGrabbed_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, int32 /*TotalHandsOnActor*/)
{
	if (!HasAuthority())
	{
		return;
	}

	if (bIsBeingRevived)
	{
		if (bVoiceRevivalChannelActive)
		{
			ServerInterruptRevival(GrabberPawn);
		}
		else
		{
			ServerStopRevival(nullptr);
		}
	}

	if (!bIsCarried)
	{
		bIsCarried = true;
		OnRep_IsCarried();
	}
}

void AScrubbyDownedBodyBase::OnServerReleased_Implementation(APawn* /*PreviousGrabberPawn*/, EScrubbyHandSide /*Hand*/, int32 RemainingHandsOnActor)
{
	if (!HasAuthority() || RemainingHandsOnActor > 0)
	{
		return;
	}

	if (bIsCarried)
	{
		bIsCarried = false;
		OnRep_IsCarried();
	}
}

void AScrubbyDownedBodyBase::OnRep_IsCarried()
{
	ApplyCarriedRagdollState(bIsCarried);
}

bool AScrubbyDownedBodyBase::HasInterruptingGhostInRange() const
{
	return FindInterruptingGhostInRange() != nullptr;
}

bool AScrubbyDownedBodyBase::ServerBeginVoiceRevival(APawn* ReviverPawn)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !IsValid(ReviverPawn) || ReviverPawn == OwningPawn || bIsCarried)
	{
		return false;
	}

	if (const AScrubbyPlayerBase* ReviverBase = Cast<AScrubbyPlayerBase>(ReviverPawn))
	{
		if (ReviverBase->IsRagdolled())
		{
			return false;
		}
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = ReviverPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			return false;
		}
	}

	if (!DoesReviverHoldRitualItem(ReviverPawn))
	{
		return false;
	}

	if (FVector::DistSquared(GetBodyWorldLocation(), ReviverPawn->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		return false;
	}

	if (HasInterruptingGhostInRange())
	{
		return false;
	}

	ActiveReviverPawn = ReviverPawn;
	bIsBeingRevived = true;
	bVoiceRevivalChannelActive = true;
	RevivalProgress = 0.0f;
	OnRep_RevivalState();

	World->GetTimerManager().SetTimer(
		RevivalTimerHandle,
		this,
		&AScrubbyDownedBodyBase::TickVoiceRevivalValidationServer,
		0.1f,
		true);

	return true;
}

bool AScrubbyDownedBodyBase::ServerCompleteVoiceRevival(APawn* ReviverPawn)
{
	if (!HasAuthority() || !IsValid(ReviverPawn) || !IsValid(OwningPawn) || ReviverPawn == OwningPawn || bIsCarried)
	{
		return false;
	}

	if (const AScrubbyPlayerBase* ReviverBase = Cast<AScrubbyPlayerBase>(ReviverPawn))
	{
		if (ReviverBase->IsRagdolled())
		{
			return false;
		}
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = ReviverPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			return false;
		}
	}

	if (!DoesReviverHoldRitualItem(ReviverPawn))
	{
		return false;
	}

	if (FVector::DistSquared(GetBodyWorldLocation(), ReviverPawn->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		return false;
	}

	if (HasInterruptingGhostInRange())
	{
		return false;
	}

	RevivalProgress = 1.0f;
	bIsBeingRevived = false;
	bVoiceRevivalChannelActive = false;
	OnRep_RevivalState();

	ExecuteSuccessfulRevivalServer(ReviverPawn);
	return true;
}

bool AScrubbyDownedBodyBase::ServerStartRevival(APawn* ReviverPawn)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !IsValid(ReviverPawn) || ReviverPawn == OwningPawn)
	{
		return false;
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = ReviverPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			return false;
		}
	}

	if (bRequireRitualItem && !DoesReviverHoldRitualItem(ReviverPawn))
	{
		return false;
	}

	if (FVector::DistSquared(GetBodyWorldLocation(), ReviverPawn->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		return false;
	}

	ActiveReviverPawn = ReviverPawn;
	bIsBeingRevived = true;
	bVoiceRevivalChannelActive = false;
	OnRep_RevivalState();

	World->GetTimerManager().SetTimer(
		RevivalTimerHandle,
		this,
		&AScrubbyDownedBodyBase::TickRevivalServer,
		0.05f,
		true);

	return true;
}

void AScrubbyDownedBodyBase::ServerStopRevival(APawn* ReviverPawn)
{
	if (!HasAuthority())
	{
		return;
	}

	if (ReviverPawn == nullptr || ActiveReviverPawn.Get() == ReviverPawn)
	{
		ActiveReviverPawn.Reset();
		bIsBeingRevived = false;
		bVoiceRevivalChannelActive = false;
		OnRep_RevivalState();

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RevivalTimerHandle);
		}
	}
}

void AScrubbyDownedBodyBase::ServerInterruptRevival(AActor* Interrupter)
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bWasChanneling = bIsBeingRevived || RevivalProgress > 0.0f;
	const bool bWasVoiceRevival = bVoiceRevivalChannelActive;
	APawn* ActiveReviver = ActiveReviverPawn.Get();

	ActiveReviverPawn.Reset();
	bIsBeingRevived = false;
	bVoiceRevivalChannelActive = false;
	RevivalProgress = 0.0f;
	OnRep_RevivalState();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevivalTimerHandle);
	}

	if (bWasVoiceRevival && IsValid(ActiveReviver))
	{
		if (UVoiceCastingComponent* VoiceCast = ActiveReviver->FindComponentByClass<UVoiceCastingComponent>())
		{
			VoiceCast->ServerInterruptActiveChant();
		}
	}

	if (bWasChanneling)
	{
		Multicast_OnRevivalInterrupted(Interrupter);
	}
}

void AScrubbyDownedBodyBase::TickVoiceRevivalValidationServer()
{
	if (!HasAuthority() || !bIsBeingRevived || !bVoiceRevivalChannelActive)
	{
		return;
	}

	APawn* Reviver = ActiveReviverPawn.Get();
	if (!IsValid(Reviver) || !IsValid(OwningPawn) || bIsCarried || !DoesReviverHoldRitualItem(Reviver))
	{
		ServerInterruptRevival(Reviver);
		return;
	}

	if (const AScrubbyPlayerBase* ReviverBase = Cast<AScrubbyPlayerBase>(Reviver))
	{
		if (ReviverBase->IsRagdolled())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = Reviver->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (FVector::DistSquared(GetBodyWorldLocation(), Reviver->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		ServerInterruptRevival(Reviver);
		return;
	}

	if (AActor* GhostInterrupter = FindInterruptingGhostInRange())
	{
		ServerInterruptRevival(GhostInterrupter);
		return;
	}
}

void AScrubbyDownedBodyBase::ExecuteSuccessfulRevivalServer(APawn* Reviver)
{
	if (!HasAuthority() || !IsValid(OwningPawn))
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevivalTimerHandle);
	}

	OwningPawn->SetActorLocation(GetBodyWorldLocation() + FVector(0.0f, 0.0f, 90.0f), false, nullptr, ETeleportType::TeleportPhysics);

	if (UScrubbyDurabilityComponent* TargetDurability = OwningPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		TargetDurability->ServerRevivePlayer(1);
	}

	if (IsValid(Reviver))
	{
		if (AScrubbyMissionPlayerState* ReviverPS = Reviver->GetPlayerState<AScrubbyMissionPlayerState>())
		{
			ReviverPS->ServerRecordRevive();
		}
	}

	OnRevivalCompleted.Broadcast(OwningPawn, Reviver);
	Destroy();
}

void AScrubbyDownedBodyBase::TickRevivalServer()
{
	if (!HasAuthority() || !bIsBeingRevived)
	{
		return;
	}

	APawn* Reviver = ActiveReviverPawn.Get();
	if (!IsValid(Reviver) || !IsValid(OwningPawn))
	{
		ServerStopRevival(nullptr);
		return;
	}

	if (const AScrubbyPlayerBase* ReviverBase = Cast<AScrubbyPlayerBase>(Reviver))
	{
		if (ReviverBase->IsRagdolled())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = Reviver->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (FVector::DistSquared(GetBodyWorldLocation(), Reviver->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		ServerStopRevival(Reviver);
		return;
	}

	if (AActor* GhostInterrupter = FindInterruptingGhostInRange())
	{
		ServerInterruptRevival(GhostInterrupter);
		return;
	}

	RevivalProgress = FMath::Clamp(RevivalProgress + (0.05f / FMath::Max(RevivalDurationSeconds, 0.5f)), 0.0f, 1.0f);
	OnRep_RevivalState();

	if (RevivalProgress >= 1.0f - KINDA_SMALL_NUMBER)
	{
		ExecuteSuccessfulRevivalServer(Reviver);
	}
}

bool AScrubbyDownedBodyBase::DoesReviverHoldRitualItem(const APawn* ReviverPawn) const
{
	const UScrubbyGrabSyncComponent* GrabComp = ReviverPawn ? ReviverPawn->FindComponentByClass<UScrubbyGrabSyncComponent>() : nullptr;
	if (!GrabComp)
	{
		return false;
	}

	auto IsRitualActor = [](const FScrubbyHandSyncState& Hand) -> bool
	{
		return Hand.IsHolding() && Cast<AScrubbyRitualItemBase>(Hand.HeldActor) != nullptr;
	};

	return IsRitualActor(GrabComp->GetHandState(EScrubbyHandSide::Left))
		|| IsRitualActor(GrabComp->GetHandState(EScrubbyHandSide::Right));
}

AActor* AScrubbyDownedBodyBase::FindInterruptingGhostInRange() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector BodyLoc = GetBodyWorldLocation();
	const float RadiusSq = FMath::Square(GhostInterruptRadius);
	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		AScrubbyGhostCharacter* Ghost = *It;
		if (!IsValid(Ghost) || !Ghost->CanInterruptRevivalRitual())
		{
			continue;
		}

		if (FVector::DistSquared(BodyLoc, Ghost->GetActorLocation()) <= RadiusSq)
		{
			return Ghost;
		}
	}

	return nullptr;
}

void AScrubbyDownedBodyBase::OnRep_RevivalState()
{
	OnRevivalProgressChanged.Broadcast(RevivalProgress, bIsBeingRevived);
}

void AScrubbyDownedBodyBase::Multicast_OnRevivalInterrupted_Implementation(AActor* Interrupter)
{
	OnRevivalInterrupted.Broadcast(Interrupter);
}
