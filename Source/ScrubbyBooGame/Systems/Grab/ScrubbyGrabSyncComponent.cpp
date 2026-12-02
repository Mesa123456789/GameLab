// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Grab/ScrubbyGrabSyncComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "ScrubbyBooGame.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "Systems/Grab/ScrubbyGrabRegistrySubsystem.h"

UScrubbyGrabSyncComponent::UScrubbyGrabSyncComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
}

void UScrubbyGrabSyncComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyGrabSyncComponent, LeftHandState);
	DOREPLIFETIME(UScrubbyGrabSyncComponent, RightHandState);
	DOREPLIFETIME(UScrubbyGrabSyncComponent, bIsScrubbing);
	DOREPLIFETIME_CONDITION(UScrubbyGrabSyncComponent, RemoteAimState, COND_SkipOwner);
}

void UScrubbyGrabSyncComponent::BeginPlay()
{
	Super::BeginPlay();
	TryInitializeLocalPlayer();
}

void UScrubbyGrabSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasOwnerAuthority())
	{
		ForceDropAll();
	}

	CleanupAllTrackedPhysics();

	Super::EndPlay(EndPlayReason);
}

void UScrubbyGrabSyncComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bLocalSetupReady)
	{
		TryInitializeLocalPlayer();
	}

	if (HasOwnerAuthority())
	{
		UpdateServerDrivenHeldActors(DeltaTime);
	}
	else if (IsOwnerLocallyControlled())
	{
		AutoSubmitClientHeldActorTransforms();
	}

	// Smoothly interpolate remote hand targets on all non-owning observers (both Listen Server viewing remote clients and Simulated Proxies).
	if (!IsOwnerLocallyControlled())
	{
		if (RemoteAimState.bHasLeftTarget)
		{
			const FVector TargetLeftLoc(RemoteAimState.LeftHandTarget);
			if (!bPrevSmoothedHasLeft)
			{
				SmoothedLeftLocation = TargetLeftLoc;
				SmoothedLeftRotation = RemoteAimState.LeftHandRotation;
			}
			else
			{
				SmoothedLeftLocation = FMath::VInterpTo(SmoothedLeftLocation, TargetLeftLoc, DeltaTime, RemoteAimInterpSpeed);
				SmoothedLeftRotation = FMath::RInterpTo(SmoothedLeftRotation, RemoteAimState.LeftHandRotation, DeltaTime, RemoteAimInterpSpeed);
			}
			bPrevSmoothedHasLeft = true;
		}
		else
		{
			bPrevSmoothedHasLeft = false;
		}

		if (RemoteAimState.bHasRightTarget)
		{
			const FVector TargetRightLoc(RemoteAimState.RightHandTarget);
			if (!bPrevSmoothedHasRight)
			{
				SmoothedRightLocation = TargetRightLoc;
				SmoothedRightRotation = RemoteAimState.RightHandRotation;
			}
			else
			{
				SmoothedRightLocation = FMath::VInterpTo(SmoothedRightLocation, TargetRightLoc, DeltaTime, RemoteAimInterpSpeed);
				SmoothedRightRotation = FMath::RInterpTo(SmoothedRightRotation, RemoteAimState.RightHandRotation, DeltaTime, RemoteAimInterpSpeed);
			}
			bPrevSmoothedHasRight = true;
		}
		else
		{
			bPrevSmoothedHasRight = false;
		}

		if (!bHasInitializedAimPitch)
		{
			SmoothedAimPitch = RemoteAimState.AimPitch;
			bHasInitializedAimPitch = true;
		}
		else
		{
			SmoothedAimPitch = FMath::FInterpTo(SmoothedAimPitch, RemoteAimState.AimPitch, DeltaTime, RemoteAimInterpSpeed);
		}

		if (!HasOwnerAuthority())
		{
			UpdateRemoteObservedHeldActors(DeltaTime);
		}

		if (const UWorld* World = GetWorld())
		{
			const double Now = World->GetTimeSeconds();
			UpdateRemoteIKCacheForHand(EScrubbyHandSide::Left, Now);
			UpdateRemoteIKCacheForHand(EScrubbyHandSide::Right, Now);
		}
	}
}

void UScrubbyGrabSyncComponent::RequestGrab(EScrubbyHandSide Hand, AActor* TargetActor, UPrimitiveComponent* TargetComponent, EScrubbyHoldMode RequestedHoldMode)
{
	if (!IsValid(TargetActor))
	{
		return;
	}

	if (HasOwnerAuthority())
	{
		Server_RequestGrab_Implementation(Hand, TargetActor, TargetComponent, RequestedHoldMode);
	}
	else if (IsOwnerLocallyControlled())
	{
		Server_RequestGrab(Hand, TargetActor, TargetComponent, RequestedHoldMode);
	}
}

void UScrubbyGrabSyncComponent::RequestRelease(EScrubbyHandSide Hand)
{
	if (HasOwnerAuthority())
	{
		Server_RequestRelease_Implementation(Hand);
	}
	else if (IsOwnerLocallyControlled())
	{
		Server_RequestRelease(Hand);
	}
}

void UScrubbyGrabSyncComponent::RequestSetReaching(EScrubbyHandSide Hand, bool bReaching)
{
	if (HasOwnerAuthority())
	{
		Server_SetReaching_Implementation(Hand, bReaching);
	}
	else if (IsOwnerLocallyControlled())
	{
		Server_SetReaching(Hand, bReaching);
	}
}

void UScrubbyGrabSyncComponent::RequestSetScrubInput(bool bScrubHeld)
{
	if (HasOwnerAuthority())
	{
		Server_SetScrubInput_Implementation(bScrubHeld);
	}
	else if (IsOwnerLocallyControlled())
	{
		Server_SetScrubInput(bScrubHeld);
	}
}

void UScrubbyGrabSyncComponent::SubmitLocalHoldTargets(bool bHasLeft, FVector LeftLoc, FRotator LeftRot, bool bHasRight, FVector RightLoc, FRotator RightRot, float AimPitch)
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	if (!LeftHandState.IsHolding() && !RightHandState.IsHolding() && !LeftHandState.bIsReaching && !RightHandState.bIsReaching)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const double MinInterval = 1.0 / FMath::Max(HoldTargetSendRateHz, 1.0f);
	if (LastHoldTargetSendTime >= 0.0 && (CurrentTime - LastHoldTargetSendTime) < MinInterval)
	{
		return;
	}
	LastHoldTargetSendTime = CurrentTime;

	FScrubbyRemoteAimState NewState;
	NewState.bHasLeftTarget = bHasLeft;
	NewState.LeftHandTarget = LeftLoc;
	NewState.LeftHandRotation = LeftRot;
	NewState.bHasRightTarget = bHasRight;
	NewState.RightHandTarget = RightLoc;
	NewState.RightHandRotation = RightRot;
	NewState.AimPitch = FMath::Clamp(AimPitch, -90.0f, 90.0f);

	if (HasOwnerAuthority())
	{
		Server_UpdateHoldTargets_Implementation(NewState);
	}
	else
	{
		Server_UpdateHoldTargets(NewState);
	}
}

void UScrubbyGrabSyncComponent::SubmitLocalHeldActorTransform(EScrubbyHandSide Hand, FVector ActorLocation, FRotator ActorRotation)
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
	if (!HandState.IsHolding() || !ShouldDriveTransformForMode(HandState.HoldMode))
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const double MinInterval = 1.0 / FMath::Max(HoldTargetSendRateHz, 1.0f);
	double& LastSendTime = (Hand == EScrubbyHandSide::Left) ? LastLeftActorTransformSendTime : LastRightActorTransformSendTime;
	if (LastSendTime >= 0.0 && (CurrentTime - LastSendTime) < MinInterval)
	{
		return;
	}
	LastSendTime = CurrentTime;

	const FVector_NetQuantize10 QuantizedLoc(ActorLocation);
	if (HasOwnerAuthority())
	{
		Server_UpdateHeldActorTransform_Implementation(Hand, QuantizedLoc, ActorRotation);
	}
	else
	{
		Server_UpdateHeldActorTransform(Hand, QuantizedLoc, ActorRotation);
	}
}

void UScrubbyGrabSyncComponent::SubmitLocalPhysicsDragTarget(EScrubbyHandSide Hand, FVector TargetLocation, FRotator TargetRotation, bool bControlRotation)
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
	if (!HandState.IsHolding() || HandState.HoldMode != EScrubbyHoldMode::PhysicsDrag)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector_NetQuantize10 QuantizedLoc(TargetLocation);
	if (HasOwnerAuthority())
	{
		// No network overhead on Listen Server host: apply every drag update immediately for single-player feel.
		Server_UpdatePhysicsDragTarget_Implementation(Hand, QuantizedLoc, TargetRotation, bControlRotation);
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const double DragSendRateHz = FMath::Max(HoldTargetSendRateHz, 45.0f);
	const double MinInterval = 1.0 / DragSendRateHz;
	double& LastSendTime = (Hand == EScrubbyHandSide::Left) ? LastLeftPhysicsDragSendTime : LastRightPhysicsDragSendTime;
	if (LastSendTime >= 0.0 && (CurrentTime - LastSendTime) < MinInterval)
	{
		return;
	}
	LastSendTime = CurrentTime;

	Server_UpdatePhysicsDragTarget(Hand, QuantizedLoc, TargetRotation, bControlRotation);
}

void UScrubbyGrabSyncComponent::ForceDropAll()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (bIsScrubbing)
	{
		bIsScrubbing = false;
		NotifyHeldToolsScrubInput(false);
		OnRep_IsScrubbing();
	}

	ReleaseHandOnServer(EScrubbyHandSide::Left);
	ReleaseHandOnServer(EScrubbyHandSide::Right);
}

void UScrubbyGrabSyncComponent::ForceReleaseActor(AActor* TargetActor)
{
	if (!HasOwnerAuthority() || !TargetActor)
	{
		return;
	}

	if (LeftHandState.HeldActor.Get() == TargetActor)
	{
		ReleaseHandOnServer(EScrubbyHandSide::Left);
	}

	if (RightHandState.HeldActor.Get() == TargetActor)
	{
		ReleaseHandOnServer(EScrubbyHandSide::Right);
	}
}

void UScrubbyGrabSyncComponent::NotifyControllerChanged()
{
	TryInitializeLocalPlayer();
}

FScrubbyHandSyncState UScrubbyGrabSyncComponent::GetHandState(EScrubbyHandSide Hand) const
{
	return GetConstHandState(Hand);
}

bool UScrubbyGrabSyncComponent::IsHandActive(EScrubbyHandSide Hand) const
{
	const FScrubbyHandSyncState& State = GetConstHandState(Hand);
	return State.bIsReaching || State.IsHolding();
}

bool UScrubbyGrabSyncComponent::IsHandHolding(EScrubbyHandSide Hand) const
{
	return GetConstHandState(Hand).IsHolding();
}

AActor* UScrubbyGrabSyncComponent::GetHeldActor(EScrubbyHandSide Hand) const
{
	return GetConstHandState(Hand).HeldActor.Get();
}

bool UScrubbyGrabSyncComponent::IsHoldingTwoHanded() const
{
	return LeftHandState.IsHolding()
		&& RightHandState.IsHolding()
		&& LeftHandState.HeldActor == RightHandState.HeldActor;
}

bool UScrubbyGrabSyncComponent::GetSmoothedRemoteHandTarget(EScrubbyHandSide Hand, FVector& OutLocation, FRotator& OutRotation) const
{
	if (Hand == EScrubbyHandSide::Left)
	{
		if (!RemoteAimState.bHasLeftTarget)
		{
			return false;
		}
		const bool bUseSmoothed = !IsOwnerLocallyControlled() && bPrevSmoothedHasLeft;
		OutLocation = bUseSmoothed ? SmoothedLeftLocation : FVector(RemoteAimState.LeftHandTarget);
		OutRotation = bUseSmoothed ? SmoothedLeftRotation : RemoteAimState.LeftHandRotation;
		return true;
	}

	if (!RemoteAimState.bHasRightTarget)
	{
		return false;
	}
	const bool bUseSmoothed = !IsOwnerLocallyControlled() && bPrevSmoothedHasRight;
	OutLocation = bUseSmoothed ? SmoothedRightLocation : FVector(RemoteAimState.RightHandTarget);
	OutRotation = bUseSmoothed ? SmoothedRightRotation : RemoteAimState.RightHandRotation;
	return true;
}

bool UScrubbyGrabSyncComponent::GetHandIKContact(EScrubbyHandSide Hand, FVector& OutWorldLocation, FRotator& OutWorldRotation) const
{
	const FScrubbyHandSyncState& State = GetConstHandState(Hand);
	if (!State.bIsReaching && !State.IsHolding())
	{
		if (!IsOwnerLocallyControlled() && RemoteIKReleaseGraceSeconds > 0.0f)
		{
			if (const UWorld* World = GetWorld())
			{
				const double LastTime = (Hand == EScrubbyHandSide::Left) ? LastValidLeftIKTime : LastValidRightIKTime;
				if (LastTime >= 0.0 && (World->GetTimeSeconds() - LastTime) <= static_cast<double>(RemoteIKReleaseGraceSeconds))
				{
					OutWorldLocation = (Hand == EScrubbyHandSide::Left) ? LastValidLeftIKLoc : LastValidRightIKLoc;
					OutWorldRotation = (Hand == EScrubbyHandSide::Left) ? LastValidLeftIKRot : LastValidRightIKRot;
					return true;
				}
			}
		}
		return false;
	}

	if (GetSmoothedRemoteHandTarget(Hand, OutWorldLocation, OutWorldRotation))
	{
		return true;
	}

	if (State.IsHolding())
	{
		if (IsValid(State.HeldComponent))
		{
			OutWorldLocation = State.HeldComponent->GetComponentLocation();
			OutWorldRotation = State.HeldComponent->GetComponentRotation();
			return true;
		}

		if (IsValid(State.HeldActor))
		{
			OutWorldLocation = State.HeldActor->GetActorLocation();
			OutWorldRotation = State.HeldActor->GetActorRotation();
			return true;
		}
	}

	return false;
}

bool UScrubbyGrabSyncComponent::CanLocallyGrabActor(AActor* CandidateActor) const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	UWorld* World = GetWorld();
	if (!IsValid(CandidateActor) || !IsValid(OwnerPawn) || !World)
	{
		return false;
	}

	bool bAllowMultiPlayer = bDefaultAllowMultiPlayerGrab;
	if (UObject* InterfaceObj = FindGrabbableInterfaceObject(CandidateActor))
	{
		bAllowMultiPlayer = IScrubbyGrabbableInterface::Execute_AllowsMultiPlayerGrab(InterfaceObj);
	}

	if (HasOwnerAuthority())
	{
		if (const UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>())
		{
			return Registry->CanAcquireActor(CandidateActor, OwnerPawn, bAllowMultiPlayer);
		}
		return true;
	}

	if (!bAllowMultiPlayer)
	{
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			const APawn* OtherPawn = *It;
			if (!IsValid(OtherPawn) || OtherPawn == OwnerPawn)
			{
				continue;
			}

			if (const UScrubbyGrabSyncComponent* OtherGrab = OtherPawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
			{
				if (OtherGrab->GetHeldActor(EScrubbyHandSide::Left) == CandidateActor
					|| OtherGrab->GetHeldActor(EScrubbyHandSide::Right) == CandidateActor)
				{
					return false;
				}
			}
		}
	}

	return true;
}

void UScrubbyGrabSyncComponent::OnRep_LeftHandState()
{
	if (LeftHandState.IsHolding())
	{
		LastLeftActorTransformSendTime = -1.0;
		LastLeftPhysicsDragSendTime = -1.0;
		LastHostActorMirrorTime = -1.0;
	}
	SyncHeldActorPhysicsForHand(EScrubbyHandSide::Left, LeftHandState);
	OnHandStateChanged.Broadcast(EScrubbyHandSide::Left, LeftHandState);
}

void UScrubbyGrabSyncComponent::OnRep_RightHandState()
{
	if (RightHandState.IsHolding())
	{
		LastRightActorTransformSendTime = -1.0;
		LastRightPhysicsDragSendTime = -1.0;
		LastHostActorMirrorTime = -1.0;
	}
	SyncHeldActorPhysicsForHand(EScrubbyHandSide::Right, RightHandState);
	OnHandStateChanged.Broadcast(EScrubbyHandSide::Right, RightHandState);
}

void UScrubbyGrabSyncComponent::OnRep_IsScrubbing()
{
	OnScrubbingChanged.Broadcast(bIsScrubbing);
}

void UScrubbyGrabSyncComponent::OnRep_RemoteAimState()
{
	if (RemoteAimState.bHasLeftTarget && !bPrevSmoothedHasLeft)
	{
		SmoothedLeftLocation = FVector(RemoteAimState.LeftHandTarget);
		SmoothedLeftRotation = RemoteAimState.LeftHandRotation;
		bPrevSmoothedHasLeft = true;
	}
	else if (!RemoteAimState.bHasLeftTarget)
	{
		bPrevSmoothedHasLeft = false;
	}

	if (RemoteAimState.bHasRightTarget && !bPrevSmoothedHasRight)
	{
		SmoothedRightLocation = FVector(RemoteAimState.RightHandTarget);
		SmoothedRightRotation = RemoteAimState.RightHandRotation;
		bPrevSmoothedHasRight = true;
	}
	else if (!RemoteAimState.bHasRightTarget)
	{
		bPrevSmoothedHasRight = false;
	}

	if (!bHasInitializedAimPitch)
	{
		SmoothedAimPitch = RemoteAimState.AimPitch;
		bHasInitializedAimPitch = true;
	}
}

void UScrubbyGrabSyncComponent::Server_RequestGrab_Implementation(EScrubbyHandSide Hand, AActor* TargetActor, UPrimitiveComponent* TargetComponent, EScrubbyHoldMode RequestedHoldMode)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	APawn* OwnerPawn = GetOwnerPawn();
	UWorld* World = GetWorld();
	if (!IsValid(OwnerPawn) || !World)
	{
		return;
	}

	if (!IsValid(TargetActor) || TargetActor == OwnerPawn)
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("Grab rejected for %s: Invalid grab target."), *OwnerPawn->GetName());
		Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Invalid grab target."));
		return;
	}

	if (TargetComponent && (!IsValid(TargetComponent) || TargetComponent->GetOwner() != TargetActor))
	{
		TargetComponent = nullptr;
	}

	const FVector PawnLocation = OwnerPawn->GetActorLocation();
	const FVector TargetPoint = TargetComponent ? TargetComponent->GetComponentLocation() : TargetActor->GetActorLocation();
	FVector BoundsOrigin = TargetPoint;
	FVector BoundsExtent = FVector::ZeroVector;
	TargetActor->GetActorBounds(false, BoundsOrigin, BoundsExtent);
	const FVector ClosestBoundsPoint = FBox::BuildAABB(BoundsOrigin, BoundsExtent).GetClosestPointTo(PawnLocation);
	const float ClosestDistSq = FMath::Min(
		FVector::DistSquared(PawnLocation, TargetPoint),
		FVector::DistSquared(PawnLocation, ClosestBoundsPoint));
	if (ClosestDistSq > FMath::Square(MaxGrabReachDistance))
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("Grab rejected for %s on %s: out of reach (dist=%.1f, max=%.1f)."),
			*OwnerPawn->GetName(), *TargetActor->GetName(), FMath::Sqrt(ClosestDistSq), MaxGrabReachDistance);
		Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Target out of grab reach."));
		return;
	}

	EScrubbyHoldMode ResolvedHoldMode = (RequestedHoldMode == EScrubbyHoldMode::None) ? EScrubbyHoldMode::GenericCameraHold : RequestedHoldMode;
	bool bAllowMultiPlayer = bDefaultAllowMultiPlayerGrab;

	UObject* InterfaceObj = FindGrabbableInterfaceObject(TargetActor);
	if (InterfaceObj)
	{
		EScrubbyHoldMode PreferredMode = ResolvedHoldMode;
		if (!IScrubbyGrabbableInterface::Execute_CanBeGrabbedBy(InterfaceObj, OwnerPawn, Hand, PreferredMode))
		{
			UE_LOG(LogScrubbyBooGame, Log, TEXT("Grab rejected for %s on %s: target refused grab."), *OwnerPawn->GetName(), *TargetActor->GetName());
			Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Target refused grab."));
			return;
		}
		if (PreferredMode != EScrubbyHoldMode::None)
		{
			ResolvedHoldMode = PreferredMode;
		}
		bAllowMultiPlayer = IScrubbyGrabbableInterface::Execute_AllowsMultiPlayerGrab(InterfaceObj);
	}

	UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>();
	if (Registry && !Registry->CanAcquireActor(TargetActor, OwnerPawn, bAllowMultiPlayer))
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("Grab rejected for %s on %s: already held by another player."), *OwnerPawn->GetName(), *TargetActor->GetName());
		Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Already held by another player."));
		return;
	}

	// Release any previous hold on this hand first before acquiring the new target.
	ReleaseHandOnServer(Hand);

	const EScrubbyHandSide OtherHand = (Hand == EScrubbyHandSide::Left) ? EScrubbyHandSide::Right : EScrubbyHandSide::Left;
	const FScrubbyHandSyncState& OtherState = GetConstHandState(OtherHand);
	if (!OtherState.IsHolding() || OtherState.HeldActor.Get() != TargetActor)
	{
		PrimaryTwoHandHoldSide = Hand;
	}

	ClearServerActorTarget(Hand);

	FScrubbyHandSyncState& HandState = GetMutableHandState(Hand);
	HandState.bIsReaching = true;
	HandState.HoldMode = ResolvedHoldMode;
	HandState.HeldActor = TargetActor;
	HandState.HeldComponent = TargetComponent;
	HandState.GrabBoneName = NAME_None;

	int32 TotalHandsOnActor = 1;
	if (Registry)
	{
		TotalHandsOnActor = Registry->RegisterHold(TargetActor, OwnerPawn);
	}

	if (ResolvedHoldMode == EScrubbyHoldMode::PhysicsDrag && bEnableServerPhysicsDrag)
	{
		UPrimitiveComponent* DragComp = FindPhysicsPrimitive(TargetActor, TargetComponent);
		if (DragComp && DragComp->IsSimulatingPhysics())
		{
			if (UPhysicsHandleComponent* Handle = EnsureServerPhysicsHandle(Hand))
			{
				// Preserve horizontal lever arm (GripPoint / HandleGrab / closest rim point) so pulling generates
				// natural yaw torque for spinning and slingshotting, while anchoring Z at DragComp's Z so floor
				// dragging still produces zero upward lift.
				FVector GrabLoc = DragComp->GetComponentLocation();
				const float AnchorZ = GrabLoc.Z;
				bool bFoundHorizontalAnchor = false;

				if (IsValid(TargetComponent) && TargetComponent->GetOwner() == TargetActor && TargetComponent != DragComp)
				{
					GrabLoc = TargetComponent->GetComponentLocation();
					bFoundHorizontalAnchor = true;
				}
				else
				{
					static const FName GripPointName(TEXT("GripPoint"));
					static const FName HandleGrabName(TEXT("HandleGrab"));
					USceneComponent* FallbackHandleComp = nullptr;

					for (UActorComponent* Comp : TargetActor->GetComponents())
					{
						if (USceneComponent* SceneComp = Cast<USceneComponent>(Comp))
						{
							if (SceneComp->GetFName() == GripPointName)
							{
								GrabLoc = SceneComp->GetComponentLocation();
								bFoundHorizontalAnchor = true;
								break;
							}
							if (!FallbackHandleComp && SceneComp->GetFName() == HandleGrabName)
							{
								FallbackHandleComp = SceneComp;
							}
						}
					}

					if (!bFoundHorizontalAnchor && FallbackHandleComp)
					{
						GrabLoc = FallbackHandleComp->GetComponentLocation();
						bFoundHorizontalAnchor = true;
					}
				}

				if (!bFoundHorizontalAnchor && IsValid(OwnerPawn))
				{
					FVector ClosestPoint = GrabLoc;
					if (DragComp->GetClosestPointOnCollision(OwnerPawn->GetActorLocation(), ClosestPoint, HandState.GrabBoneName) >= 0.0f)
					{
						GrabLoc = ClosestPoint;
					}
				}

				GrabLoc.Z = AnchorZ;
				Handle->GrabComponentAtLocation(DragComp, HandState.GrabBoneName, GrabLoc);
				HandState.HeldComponent = DragComp;
			}
		}
	}

	if (InterfaceObj)
	{
		IScrubbyGrabbableInterface::Execute_OnServerGrabbed(InterfaceObj, OwnerPawn, Hand, TotalHandsOnActor);
		if (bIsScrubbing)
		{
			IScrubbyGrabbableInterface::Execute_OnServerScrubInputChanged(InterfaceObj, OwnerPawn, true);
		}
	}

	NotifyHandRep(Hand);
}

void UScrubbyGrabSyncComponent::Server_RequestRelease_Implementation(EScrubbyHandSide Hand)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	ReleaseHandOnServer(Hand);
}

void UScrubbyGrabSyncComponent::Server_SetReaching_Implementation(EScrubbyHandSide Hand, bool bReaching)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	FScrubbyHandSyncState& HandState = GetMutableHandState(Hand);
	if (HandState.bIsReaching == bReaching)
	{
		return;
	}

	HandState.bIsReaching = bReaching;
	if (!bReaching && !HandState.IsHolding())
	{
		if (Hand == EScrubbyHandSide::Left)
		{
			RemoteAimState.bHasLeftTarget = false;
		}
		else
		{
			RemoteAimState.bHasRightTarget = false;
		}
	}

	NotifyHandRep(Hand);
}

void UScrubbyGrabSyncComponent::Server_SetScrubInput_Implementation(bool bScrubHeld)
{
	if (!HasOwnerAuthority() || bIsScrubbing == bScrubHeld)
	{
		return;
	}

	bIsScrubbing = bScrubHeld;
	NotifyHeldToolsScrubInput(bIsScrubbing);
	OnRep_IsScrubbing();
}

void UScrubbyGrabSyncComponent::Server_UpdateHoldTargets_Implementation(const FScrubbyRemoteAimState& NewAimState)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	RemoteAimState.bHasLeftTarget = NewAimState.bHasLeftTarget;
	RemoteAimState.LeftHandTarget = NewAimState.LeftHandTarget;
	RemoteAimState.LeftHandRotation = NewAimState.LeftHandRotation;
	RemoteAimState.bHasRightTarget = NewAimState.bHasRightTarget;
	RemoteAimState.RightHandTarget = NewAimState.RightHandTarget;
	RemoteAimState.RightHandRotation = NewAimState.RightHandRotation;
	RemoteAimState.AimPitch = FMath::Clamp(NewAimState.AimPitch, -90.0f, 90.0f);
}

void UScrubbyGrabSyncComponent::Server_UpdatePhysicsDragTarget_Implementation(EScrubbyHandSide Hand, FVector_NetQuantize10 TargetLocation, FRotator TargetRotation, bool bControlRotation)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
	if (!HandState.IsHolding() || HandState.HoldMode != EScrubbyHoldMode::PhysicsDrag)
	{
		return;
	}

	const APawn* OwnerPawn = GetOwnerPawn();
	UPhysicsHandleComponent* Handle = GetServerPhysicsHandle(Hand);
	UPrimitiveComponent* GrabbedComp = Handle ? Handle->GetGrabbedComponent() : nullptr;
	if (!IsValid(OwnerPawn) || !Handle || !IsValid(GrabbedComp))
	{
		return;
	}

	const FVector PawnLocation = OwnerPawn->GetActorLocation();
	const FVector GrabbedLocation = GrabbedComp->GetComponentLocation();
	if (FVector::DistSquared(PawnLocation, GrabbedLocation) > FMath::Square(MaxPhysicsDragDistance * 1.5f))
	{
		ReleaseHandOnServer(Hand);
		return;
	}

	FVector TargetLoc(TargetLocation);
	if (!bControlRotation)
	{
		// Floor-drag mode: lock Z to the grabbed body's current Z so gravity keeps the prop grounded
		// and looking up/down with the camera never levitates it.
		TargetLoc.Z = GrabbedLocation.Z;

		FVector OffsetXY = TargetLoc - PawnLocation;
		OffsetXY.Z = 0.0f;
		if (OffsetXY.SizeSquared2D() > FMath::Square(MaxPhysicsDragDistance))
		{
			const FVector ClampedXY = OffsetXY.GetSafeNormal2D() * MaxPhysicsDragDistance;
			TargetLoc.X = PawnLocation.X + ClampedXY.X;
			TargetLoc.Y = PawnLocation.Y + ClampedXY.Y;
		}
	}
	else
	{
		const FVector Offset = TargetLoc - PawnLocation;
		if (Offset.SizeSquared() > FMath::Square(MaxPhysicsDragDistance))
		{
			TargetLoc = PawnLocation + Offset.GetSafeNormal() * MaxPhysicsDragDistance;
		}
	}

	GrabbedComp->WakeRigidBody(HandState.GrabBoneName);

	if (bControlRotation)
	{
		Handle->SetTargetLocationAndRotation(TargetLoc, TargetRotation);
	}
	else
	{
		Handle->SetTargetLocation(TargetLoc);
	}
}

void UScrubbyGrabSyncComponent::Server_UpdateHeldActorTransform_Implementation(EScrubbyHandSide Hand, FVector_NetQuantize10 ActorLocation, FRotator ActorRotation)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
	if (!HandState.IsHolding() || !ShouldDriveTransformForMode(HandState.HoldMode))
	{
		return;
	}

	if (Hand == EScrubbyHandSide::Left)
	{
		ServerLeftActorTargetLoc = FVector(ActorLocation);
		ServerLeftActorTargetRot = ActorRotation;
		bHasServerLeftActorTarget = true;

		RemoteAimState.LeftHeldActorLocation = ActorLocation;
		RemoteAimState.LeftHeldActorRotation = ActorRotation;
		RemoteAimState.bHasLeftHeldActorTransform = true;
	}
	else
	{
		ServerRightActorTargetLoc = FVector(ActorLocation);
		ServerRightActorTargetRot = ActorRotation;
		bHasServerRightActorTarget = true;

		RemoteAimState.RightHeldActorLocation = ActorLocation;
		RemoteAimState.RightHeldActorRotation = ActorRotation;
		RemoteAimState.bHasRightHeldActorTransform = true;
	}
}

void UScrubbyGrabSyncComponent::Client_NotifyGrabRejected_Implementation(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason)
{
	if (IsValid(TargetActor) && TargetActor->GetAttachParentActor() == GetOwner())
	{
		TargetActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	OnGrabRejected.Broadcast(Hand, TargetActor, Reason);
}

void UScrubbyGrabSyncComponent::TryInitializeLocalPlayer()
{
	if (bLocalSetupReady)
	{
		return;
	}

	APawn* OwnerPawn = GetOwnerPawn();
	if (!OwnerPawn || !OwnerPawn->HasActorBegunPlay() || !OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	if (APlayerController* LocalPC = Cast<APlayerController>(OwnerPawn->GetController()))
	{
		bLocalSetupReady = true;
		OnLocalPlayerReady.Broadcast(LocalPC);
	}
}

FScrubbyHandSyncState& UScrubbyGrabSyncComponent::GetMutableHandState(EScrubbyHandSide Hand)
{
	return (Hand == EScrubbyHandSide::Left) ? LeftHandState : RightHandState;
}

const FScrubbyHandSyncState& UScrubbyGrabSyncComponent::GetConstHandState(EScrubbyHandSide Hand) const
{
	return (Hand == EScrubbyHandSide::Left) ? LeftHandState : RightHandState;
}

void UScrubbyGrabSyncComponent::NotifyHandRep(EScrubbyHandSide Hand)
{
	if (Hand == EScrubbyHandSide::Left)
	{
		OnRep_LeftHandState();
	}
	else
	{
		OnRep_RightHandState();
	}
}

bool UScrubbyGrabSyncComponent::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}

bool UScrubbyGrabSyncComponent::IsOwnerLocallyControlled() const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}

APawn* UScrubbyGrabSyncComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

UObject* UScrubbyGrabSyncComponent::FindGrabbableInterfaceObject(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		return nullptr;
	}

	if (TargetActor->Implements<UScrubbyGrabbableInterface>())
	{
		return TargetActor;
	}

	for (UActorComponent* Component : TargetActor->GetComponents())
	{
		if (IsValid(Component) && Component->Implements<UScrubbyGrabbableInterface>())
		{
			return Component;
		}
	}

	return nullptr;
}

UPrimitiveComponent* UScrubbyGrabSyncComponent::FindPhysicsPrimitive(AActor* TargetActor, UPrimitiveComponent* PreferredComponent)
{
	if (!IsValid(TargetActor))
	{
		return nullptr;
	}

	if (IsValid(PreferredComponent) && PreferredComponent->GetOwner() == TargetActor && PreferredComponent->IsSimulatingPhysics())
	{
		return PreferredComponent;
	}

	if (UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(TargetActor->GetRootComponent()))
	{
		if (RootPrim->IsSimulatingPhysics())
		{
			return RootPrim;
		}
	}

	for (UActorComponent* Comp : TargetActor->GetComponents())
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
		{
			if (Prim->IsSimulatingPhysics())
			{
				return Prim;
			}
		}
	}

	if (IsValid(PreferredComponent) && PreferredComponent->GetOwner() == TargetActor)
	{
		return PreferredComponent;
	}

	return Cast<UPrimitiveComponent>(TargetActor->GetRootComponent());
}

bool UScrubbyGrabSyncComponent::ShouldDriveTransformForMode(EScrubbyHoldMode Mode)
{
	return Mode == EScrubbyHoldMode::GenericCameraHold || Mode == EScrubbyHoldMode::ToolGrip;
}

void UScrubbyGrabSyncComponent::ReleaseHandOnServer(EScrubbyHandSide Hand)
{
	FScrubbyHandSyncState& HandState = GetMutableHandState(Hand);
	const bool bHadState = HandState.IsHolding() || HandState.bIsReaching;
	AActor* PreviousActor = HandState.HeldActor.Get();

	ReleaseServerPhysicsHandle(Hand);
	ClearServerActorTarget(Hand);

	if (Hand == EScrubbyHandSide::Left)
	{
		RemoteAimState.bHasLeftTarget = false;
	}
	else
	{
		RemoteAimState.bHasRightTarget = false;
	}

	HandState.bIsReaching = false;
	HandState.HoldMode = EScrubbyHoldMode::None;
	HandState.HeldActor = nullptr;
	HandState.HeldComponent = nullptr;
	HandState.GrabBoneName = NAME_None;

	const EScrubbyHandSide OtherHand = (Hand == EScrubbyHandSide::Left) ? EScrubbyHandSide::Right : EScrubbyHandSide::Left;
	if (IsValid(PreviousActor) && GetConstHandState(OtherHand).HeldActor.Get() == PreviousActor)
	{
		PrimaryTwoHandHoldSide = OtherHand;
	}

	if (IsValid(PreviousActor))
	{
		APawn* OwnerPawn = GetOwnerPawn();
		int32 RemainingHands = 0;
		if (UWorld* World = GetWorld())
		{
			if (UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>())
			{
				RemainingHands = Registry->UnregisterHold(PreviousActor, OwnerPawn);
			}
		}

		if (UObject* InterfaceObj = FindGrabbableInterfaceObject(PreviousActor))
		{
			IScrubbyGrabbableInterface::Execute_OnServerReleased(InterfaceObj, OwnerPawn, Hand, RemainingHands);
		}
	}

	if (bHadState)
	{
		NotifyHandRep(Hand);
	}
}

void UScrubbyGrabSyncComponent::ClearServerActorTarget(EScrubbyHandSide Hand)
{
	if (Hand == EScrubbyHandSide::Left)
	{
		bHasServerLeftActorTarget = false;
		ServerLeftActorTargetLoc = FVector::ZeroVector;
		ServerLeftActorTargetRot = FRotator::ZeroRotator;
		RemoteAimState.bHasLeftHeldActorTransform = false;
	}
	else
	{
		bHasServerRightActorTarget = false;
		ServerRightActorTargetLoc = FVector::ZeroVector;
		ServerRightActorTargetRot = FRotator::ZeroRotator;
		RemoteAimState.bHasRightHeldActorTransform = false;
	}
}

void UScrubbyGrabSyncComponent::SyncHeldActorPhysicsForHand(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState)
{
	TWeakObjectPtr<AActor>& PrevActorSlot = (Hand == EScrubbyHandSide::Left) ? PrevLeftHeldActor : PrevRightHeldActor;
	TWeakObjectPtr<UPrimitiveComponent>& PrevCompSlot = (Hand == EScrubbyHandSide::Left) ? PrevLeftHeldComponent : PrevRightHeldComponent;
	EScrubbyHoldMode& PrevModeSlot = (Hand == EScrubbyHandSide::Left) ? PrevLeftHoldMode : PrevRightHoldMode;

	AActor* PrevActor = PrevActorSlot.Get();
	UPrimitiveComponent* PrevComp = PrevCompSlot.Get();
	const EScrubbyHoldMode PrevMode = PrevModeSlot;

	const bool bPrevManaged = IsValid(PrevActor) && ShouldDriveTransformForMode(PrevMode);
	const bool bNewManaged = NewState.IsHolding() && ShouldDriveTransformForMode(NewState.HoldMode);

	if (bPrevManaged && (!bNewManaged || PrevActor != NewState.HeldActor.Get()))
	{
		const EScrubbyHandSide OtherHand = (Hand == EScrubbyHandSide::Left) ? EScrubbyHandSide::Right : EScrubbyHandSide::Left;
		const FScrubbyHandSyncState& OtherState = GetConstHandState(OtherHand);
		const bool bStillHeldByOtherHand = OtherState.IsHolding() && OtherState.HeldActor.Get() == PrevActor && ShouldDriveTransformForMode(OtherState.HoldMode);

		bool bStillHeldByAnyPlayerOnServer = false;
		if (HasOwnerAuthority())
		{
			if (const UWorld* World = GetWorld())
			{
				if (const UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>())
				{
					bStillHeldByAnyPlayerOnServer = Registry->GetTotalHoldCount(PrevActor) > 0;
				}
			}
		}

		if (!bStillHeldByOtherHand && !bStillHeldByAnyPlayerOnServer)
		{
			RestorePhysicsForReleasedActor(PrevActor, PrevComp);
		}
	}

	if (bNewManaged && IsValid(NewState.HeldActor))
	{
		AActor* HeldActor = NewState.HeldActor.Get();
		AActor* OwnerActor = GetOwner();
		const bool bHasGrabbableInterface = (FindGrabbableInterfaceObject(HeldActor) != nullptr);

		for (UActorComponent* Comp : HeldActor->GetComponents())
		{
			UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
			if (!IsValid(Prim))
			{
				continue;
			}

			const bool bIsMovableRoot = (Prim == HeldActor->GetRootComponent()) && (Prim->Mobility == EComponentMobility::Movable);
			const TWeakObjectPtr<UPrimitiveComponent> WeakPrim(Prim);
			if (bDisableHeldActorPhysics)
			{
				if (!SavedPhysicsStates.Contains(WeakPrim))
				{
					// Grabbable physics items/tools (e.g. BP_CleaningTool) may already have Blueprint-disabled physics a frame early;
					// guarantee the movable root always restores SimulatePhysics on final release.
					const bool bShouldRestorePhysics = Prim->IsSimulatingPhysics() || (bHasGrabbableInterface && bIsMovableRoot);
					SavedPhysicsStates.Add(WeakPrim, bShouldRestorePhysics);
				}
				if (Prim->IsSimulatingPhysics())
				{
					Prim->SetSimulatePhysics(false);
				}
			}

			if (bDisableHeldActorSolidCollision)
			{
				const ECollisionEnabled::Type CurrentCol = Prim->GetCollisionEnabled();
				if (CurrentCol == ECollisionEnabled::QueryAndPhysics || CurrentCol == ECollisionEnabled::PhysicsOnly)
				{
					if (!SavedCollisionEnabledStates.Contains(WeakPrim))
					{
						SavedCollisionEnabledStates.Add(WeakPrim, CurrentCol);
					}
					Prim->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				}
				else if (bHasGrabbableInterface && bIsMovableRoot && !SavedCollisionEnabledStates.Contains(WeakPrim))
				{
					SavedCollisionEnabledStates.Add(WeakPrim, ECollisionEnabled::QueryAndPhysics);
				}

				const ECollisionResponse CurrentPawnResp = Prim->GetCollisionResponseToChannel(ECC_Pawn);
				if (CurrentPawnResp == ECR_Block)
				{
					if (!SavedPawnCollisionResponses.Contains(WeakPrim))
					{
						SavedPawnCollisionResponses.Add(WeakPrim, CurrentPawnResp);
					}
					Prim->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
				}
			}

			if (OwnerActor)
			{
				Prim->IgnoreActorWhenMoving(OwnerActor, true);
			}
		}

		if (OwnerActor)
		{
			if (UPrimitiveComponent* OwnerRoot = Cast<UPrimitiveComponent>(OwnerActor->GetRootComponent()))
			{
				OwnerRoot->IgnoreActorWhenMoving(HeldActor, true);
			}
		}

		if (bPauseClientMovementRepWhileHolding && !HasOwnerAuthority())
		{
			const TWeakObjectPtr<AActor> WeakHeldActor(HeldActor);
			if (!SavedReplicateMovementStates.Contains(WeakHeldActor))
			{
				SavedReplicateMovementStates.Add(WeakHeldActor, HeldActor->IsReplicatingMovement());
			}
			if (HeldActor->IsReplicatingMovement())
			{
				HeldActor->SetReplicateMovement(false);
			}
		}
	}

	PrevActorSlot = NewState.HeldActor.Get();
	PrevCompSlot = NewState.HeldComponent.Get();
	PrevModeSlot = NewState.HoldMode;
}

void UScrubbyGrabSyncComponent::RestorePhysicsForReleasedActor(AActor* ReleasedActor, UPrimitiveComponent* /*ReleasedComponent*/)
{
	if (!IsValid(ReleasedActor))
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	APawn* OwnerPawn = GetOwnerPawn();
	const bool bAuthority = HasOwnerAuthority();

	if (bAuthority && bPreventDropWallPenetration)
	{
		ResolveDropWallPenetration(ReleasedActor, OwnerPawn);
	}

	if (OwnerActor)
	{
		if (UPrimitiveComponent* OwnerRoot = Cast<UPrimitiveComponent>(OwnerActor->GetRootComponent()))
		{
			OwnerRoot->IgnoreActorWhenMoving(ReleasedActor, false);
		}
	}

	FVector CappedDropVelocity = FVector::ZeroVector;
	if (bAuthority && IsValid(OwnerPawn) && DropInheritedVelocityScale > 0.0f && MaxDropInheritedSpeed > 0.0f)
	{
		CappedDropVelocity = OwnerPawn->GetVelocity() * DropInheritedVelocityScale;
		if (CappedDropVelocity.SizeSquared() > FMath::Square(MaxDropInheritedSpeed))
		{
			CappedDropVelocity = CappedDropVelocity.GetSafeNormal() * MaxDropInheritedSpeed;
		}
	}

	for (UActorComponent* Comp : ReleasedActor->GetComponents())
	{
		UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
		if (!IsValid(Prim))
		{
			continue;
		}

		if (OwnerActor)
		{
			Prim->IgnoreActorWhenMoving(OwnerActor, false);
		}

		const TWeakObjectPtr<UPrimitiveComponent> WeakPrim(Prim);

		// Restore collision channels/enabled BEFORE re-enabling physics simulation.
		ECollisionEnabled::Type SavedCol = ECollisionEnabled::QueryAndPhysics;
		if (SavedCollisionEnabledStates.RemoveAndCopyValue(WeakPrim, SavedCol))
		{
			if (bDisableHeldActorSolidCollision)
			{
				Prim->SetCollisionEnabled(SavedCol);
			}
		}

		ECollisionResponse SavedPawnResp = ECR_Block;
		if (SavedPawnCollisionResponses.RemoveAndCopyValue(WeakPrim, SavedPawnResp))
		{
			if (bDisableHeldActorSolidCollision)
			{
				Prim->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnResp);
			}
		}

		bool bWasSimulating = false;
		if (SavedPhysicsStates.RemoveAndCopyValue(WeakPrim, bWasSimulating))
		{
			if (bWasSimulating && bDisableHeldActorPhysics)
			{
				Prim->SetSimulatePhysics(true);
				if (bAuthority)
				{
					Prim->SetPhysicsLinearVelocity(CappedDropVelocity, false);

					FVector AngularVelDeg = FVector::ZeroVector;
					if (bTipUprightTallPropsOnDrop && Prim == ReleasedActor->GetRootComponent())
					{
						const FVector BoundsExtent = Prim->Bounds.BoxExtent;
						const float MaxHorizontal = FMath::Max(BoundsExtent.X, BoundsExtent.Y);
						const bool bTallThin = BoundsExtent.Z > 35.0f && BoundsExtent.Z > (MaxHorizontal * 1.8f);
						const bool bNearlyVertical = FMath::Abs(FVector::DotProduct(ReleasedActor->GetActorUpVector(), FVector::UpVector)) > 0.985f;
						if (bTallThin && bNearlyVertical)
						{
							// Gentle tip impulse so mops/brooms topple onto the floor instead of balancing straight up.
							AngularVelDeg = FVector(35.0f, 20.0f, 0.0f);
						}
					}
					Prim->SetPhysicsAngularVelocityInDegrees(AngularVelDeg, false);
				}
			}
		}
	}

	bool bWasReplicatingMovement = false;
	if (SavedReplicateMovementStates.RemoveAndCopyValue(TWeakObjectPtr<AActor>(ReleasedActor), bWasReplicatingMovement))
	{
		if (bWasReplicatingMovement && bPauseClientMovementRepWhileHolding)
		{
			ReleasedActor->SetReplicateMovement(true);
		}
	}
}

void UScrubbyGrabSyncComponent::ResolveDropWallPenetration(AActor* ReleasedActor, const APawn* OwnerPawn) const
{
	UWorld* World = GetWorld();
	UPrimitiveComponent* RootPrim = IsValid(ReleasedActor) ? Cast<UPrimitiveComponent>(ReleasedActor->GetRootComponent()) : nullptr;
	if (!World || !IsValid(RootPrim) || !IsValid(OwnerPawn))
	{
		return;
	}

	const FVector CurrentLoc = ReleasedActor->GetActorLocation();
	const FQuat CurrentQuat = ReleasedActor->GetActorQuat();
	const FVector HalfExtent = (RootPrim->Bounds.BoxExtent * 0.85f).ComponentMax(FVector(8.0f));
	const FCollisionShape TestShape = FCollisionShape::MakeBox(HalfExtent);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyDropDepenetration), false);
	QueryParams.AddIgnoredActor(ReleasedActor);
	QueryParams.AddIgnoredActor(OwnerPawn);

	if (!World->OverlapBlockingTestByChannel(CurrentLoc, CurrentQuat, ECC_WorldStatic, TestShape, QueryParams))
	{
		return;
	}

	const FVector SafeAnchor = OwnerPawn->GetActorLocation() + FVector(0.0f, 0.0f, 20.0f);
	for (int32 Step = 1; Step <= 4; ++Step)
	{
		const float Alpha = static_cast<float>(Step) * 0.25f;
		const FVector CandidateLoc = FMath::Lerp(CurrentLoc, SafeAnchor, Alpha);
		if (!World->OverlapBlockingTestByChannel(CandidateLoc, CurrentQuat, ECC_WorldStatic, TestShape, QueryParams))
		{
			ReleasedActor->SetActorLocation(CandidateLoc, false, nullptr, ETeleportType::TeleportPhysics);
			return;
		}
	}

	ReleasedActor->SetActorLocation(SafeAnchor, false, nullptr, ETeleportType::TeleportPhysics);
}

void UScrubbyGrabSyncComponent::UpdateRemoteIKCacheForHand(EScrubbyHandSide Hand, double CurrentTime)
{
	const FScrubbyHandSyncState& State = GetConstHandState(Hand);
	if (!State.bIsReaching && !State.IsHolding())
	{
		return;
	}

	FVector LiveLoc = FVector::ZeroVector;
	FRotator LiveRot = FRotator::ZeroRotator;
	bool bHasLive = GetSmoothedRemoteHandTarget(Hand, LiveLoc, LiveRot);
	if (!bHasLive && State.IsHolding())
	{
		if (IsValid(State.HeldComponent))
		{
			LiveLoc = State.HeldComponent->GetComponentLocation();
			LiveRot = State.HeldComponent->GetComponentRotation();
			bHasLive = true;
		}
		else if (IsValid(State.HeldActor))
		{
			LiveLoc = State.HeldActor->GetActorLocation();
			LiveRot = State.HeldActor->GetActorRotation();
			bHasLive = true;
		}
	}

	if (bHasLive)
	{
		if (Hand == EScrubbyHandSide::Left)
		{
			LastValidLeftIKLoc = LiveLoc;
			LastValidLeftIKRot = LiveRot;
			LastValidLeftIKTime = CurrentTime;
		}
		else
		{
			LastValidRightIKLoc = LiveLoc;
			LastValidRightIKRot = LiveRot;
			LastValidRightIKTime = CurrentTime;
		}
	}
}

void UScrubbyGrabSyncComponent::CleanupAllTrackedPhysics()
{
	if (PrevLeftHeldActor.IsValid() && ShouldDriveTransformForMode(PrevLeftHoldMode))
	{
		RestorePhysicsForReleasedActor(PrevLeftHeldActor.Get(), PrevLeftHeldComponent.Get());
	}
	if (PrevRightHeldActor.IsValid() && ShouldDriveTransformForMode(PrevRightHoldMode))
	{
		RestorePhysicsForReleasedActor(PrevRightHeldActor.Get(), PrevRightHeldComponent.Get());
	}

	AActor* OwnerActor = GetOwner();
	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, ECollisionEnabled::Type>& Pair : SavedCollisionEnabledStates)
	{
		if (UPrimitiveComponent* Prim = Pair.Key.Get())
		{
			if (OwnerActor)
			{
				Prim->IgnoreActorWhenMoving(OwnerActor, false);
			}
			if (bDisableHeldActorSolidCollision)
			{
				Prim->SetCollisionEnabled(Pair.Value);
			}
		}
	}
	SavedCollisionEnabledStates.Reset();

	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, ECollisionResponse>& Pair : SavedPawnCollisionResponses)
	{
		if (UPrimitiveComponent* Prim = Pair.Key.Get())
		{
			if (bDisableHeldActorSolidCollision)
			{
				Prim->SetCollisionResponseToChannel(ECC_Pawn, Pair.Value);
			}
		}
	}
	SavedPawnCollisionResponses.Reset();

	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, bool>& Pair : SavedPhysicsStates)
	{
		if (UPrimitiveComponent* Prim = Pair.Key.Get())
		{
			if (OwnerActor)
			{
				Prim->IgnoreActorWhenMoving(OwnerActor, false);
			}
			if (Pair.Value && bDisableHeldActorPhysics)
			{
				Prim->SetSimulatePhysics(true);
			}
		}
	}
	SavedPhysicsStates.Reset();

	for (const TPair<TWeakObjectPtr<AActor>, bool>& Pair : SavedReplicateMovementStates)
	{
		if (AActor* HeldActor = Pair.Key.Get())
		{
			if (Pair.Value && bPauseClientMovementRepWhileHolding)
			{
				HeldActor->SetReplicateMovement(true);
			}
		}
	}
	SavedReplicateMovementStates.Reset();

	PrevLeftHeldActor.Reset();
	PrevLeftHeldComponent.Reset();
	PrevLeftHoldMode = EScrubbyHoldMode::None;
	PrevRightHeldActor.Reset();
	PrevRightHeldComponent.Reset();
	PrevRightHoldMode = EScrubbyHoldMode::None;
}

UPhysicsHandleComponent* UScrubbyGrabSyncComponent::EnsureServerPhysicsHandle(EScrubbyHandSide Hand)
{
	AActor* OwnerActor = GetOwner();
	if (!IsValid(OwnerActor) || !HasOwnerAuthority())
	{
		return nullptr;
	}

	TObjectPtr<UPhysicsHandleComponent>& HandleSlot =
		(Hand == EScrubbyHandSide::Left) ? ServerLeftPhysicsHandle : ServerRightPhysicsHandle;

	if (!IsValid(HandleSlot))
	{
		HandleSlot = NewObject<UPhysicsHandleComponent>(OwnerActor);
		if (HandleSlot)
		{
			HandleSlot->LinearStiffness = ServerPhysicsHandleLinearStiffness;
			HandleSlot->LinearDamping = ServerPhysicsHandleLinearDamping;
			HandleSlot->RegisterComponent();
		}
	}

	return HandleSlot.Get();
}

UPhysicsHandleComponent* UScrubbyGrabSyncComponent::GetServerPhysicsHandle(EScrubbyHandSide Hand) const
{
	return (Hand == EScrubbyHandSide::Left) ? ServerLeftPhysicsHandle.Get() : ServerRightPhysicsHandle.Get();
}

void UScrubbyGrabSyncComponent::ReleaseServerPhysicsHandle(EScrubbyHandSide Hand)
{
	if (UPhysicsHandleComponent* Handle = GetServerPhysicsHandle(Hand))
	{
		if (Handle->GetGrabbedComponent())
		{
			Handle->ReleaseComponent();
		}
	}
}

void UScrubbyGrabSyncComponent::UpdateServerPhysicsHandles()
{
	const APawn* OwnerPawn = GetOwnerPawn();
	if (!IsValid(OwnerPawn))
	{
		return;
	}

	auto UpdateSingleHand = [this, OwnerPawn](EScrubbyHandSide Hand, bool bHasTarget, const FVector& TargetLoc, const FRotator& TargetRot)
	{
		const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
		if (HandState.HoldMode != EScrubbyHoldMode::PhysicsDrag || !bHasTarget)
		{
			return;
		}

		UPhysicsHandleComponent* Handle = GetServerPhysicsHandle(Hand);
		if (!Handle || !Handle->GetGrabbedComponent())
		{
			return;
		}

		if (FVector::DistSquared(OwnerPawn->GetActorLocation(), TargetLoc) > FMath::Square(MaxPhysicsDragDistance))
		{
			ReleaseHandOnServer(Hand);
			return;
		}

		Handle->SetTargetLocationAndRotation(TargetLoc, TargetRot);
	};

	UpdateSingleHand(EScrubbyHandSide::Left, RemoteAimState.bHasLeftTarget, FVector(RemoteAimState.LeftHandTarget), RemoteAimState.LeftHandRotation);
	UpdateSingleHand(EScrubbyHandSide::Right, RemoteAimState.bHasRightTarget, FVector(RemoteAimState.RightHandTarget), RemoteAimState.RightHandRotation);
}

void UScrubbyGrabSyncComponent::UpdateServerDrivenHeldActors(float DeltaTime)
{
	// Auto-release any hand whose held actor became invalid or is being destroyed.
	if (LeftHandState.HoldMode != EScrubbyHoldMode::None && (!IsValid(LeftHandState.HeldActor) || LeftHandState.HeldActor->IsActorBeingDestroyed()))
	{
		ReleaseHandOnServer(EScrubbyHandSide::Left);
	}
	if (RightHandState.HoldMode != EScrubbyHoldMode::None && (!IsValid(RightHandState.HeldActor) || RightHandState.HeldActor->IsActorBeingDestroyed()))
	{
		ReleaseHandOnServer(EScrubbyHandSide::Right);
	}

	if (!bDriveHeldActorTransformOnServer)
	{
		return;
	}

	if (IsOwnerLocallyControlled())
	{
		SyncHostHeldActorTransformsToRemoteAim();
		return;
	}

	// Two-handed hold on the same actor: drive once using explicit actor transform target (never hand-IK bone rotation).
	if (IsHoldingTwoHanded() && ShouldDriveTransformForMode(LeftHandState.HoldMode))
	{
		AActor* HeldActor = LeftHandState.HeldActor.Get();
		FVector TargetLoc = FVector::ZeroVector;
		FRotator TargetRot = FRotator::ZeroRotator;
		bool bHasTarget = false;

		const bool bPrimaryIsLeft = (PrimaryTwoHandHoldSide == EScrubbyHandSide::Left);
		const bool bHasPrimaryExplicit = bPrimaryIsLeft ? bHasServerLeftActorTarget : bHasServerRightActorTarget;
		const bool bHasSecondaryExplicit = bPrimaryIsLeft ? bHasServerRightActorTarget : bHasServerLeftActorTarget;

		if (bHasPrimaryExplicit)
		{
			TargetLoc = bPrimaryIsLeft ? ServerLeftActorTargetLoc : ServerRightActorTargetLoc;
			TargetRot = bPrimaryIsLeft ? ServerLeftActorTargetRot : ServerRightActorTargetRot;
			bHasTarget = true;
		}
		else if (bHasSecondaryExplicit)
		{
			TargetLoc = bPrimaryIsLeft ? ServerRightActorTargetLoc : ServerLeftActorTargetLoc;
			TargetRot = bPrimaryIsLeft ? ServerRightActorTargetRot : ServerLeftActorTargetRot;
			bHasTarget = true;
		}

		if (bHasTarget && IsValid(HeldActor))
		{
			ApplyServerDrivenTransform(HeldActor, TargetLoc, TargetRot, DeltaTime);
		}
		return;
	}

	auto DriveSingleHand = [this, DeltaTime](EScrubbyHandSide Hand)
	{
		const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
		if (!HandState.IsHolding() || !ShouldDriveTransformForMode(HandState.HoldMode))
		{
			return;
		}

		const bool bIsLeft = (Hand == EScrubbyHandSide::Left);
		const bool bHasExplicit = bIsLeft ? bHasServerLeftActorTarget : bHasServerRightActorTarget;

		if (bHasExplicit)
		{
			ApplyServerDrivenTransform(
				HandState.HeldActor.Get(),
				bIsLeft ? ServerLeftActorTargetLoc : ServerRightActorTargetLoc,
				bIsLeft ? ServerLeftActorTargetRot : ServerRightActorTargetRot,
				DeltaTime);
		}
	};

	DriveSingleHand(EScrubbyHandSide::Left);
	DriveSingleHand(EScrubbyHandSide::Right);
}

void UScrubbyGrabSyncComponent::AutoSubmitClientHeldActorTransforms()
{
	if (!IsOwnerLocallyControlled() || HasOwnerAuthority())
	{
		return;
	}

	if (LeftHandState.IsHolding() && ShouldDriveTransformForMode(LeftHandState.HoldMode) && IsValid(LeftHandState.HeldActor))
	{
		SubmitLocalHeldActorTransform(
			EScrubbyHandSide::Left,
			LeftHandState.HeldActor->GetActorLocation(),
			LeftHandState.HeldActor->GetActorRotation());
	}

	if (RightHandState.IsHolding() && ShouldDriveTransformForMode(RightHandState.HoldMode) && IsValid(RightHandState.HeldActor))
	{
		SubmitLocalHeldActorTransform(
			EScrubbyHandSide::Right,
			RightHandState.HeldActor->GetActorLocation(),
			RightHandState.HeldActor->GetActorRotation());
	}
}

void UScrubbyGrabSyncComponent::SyncHostHeldActorTransformsToRemoteAim()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const double MinInterval = 1.0 / FMath::Max(HoldTargetSendRateHz, 1.0f);
	if (LastHostActorMirrorTime >= 0.0 && (CurrentTime - LastHostActorMirrorTime) < MinInterval)
	{
		return;
	}
	LastHostActorMirrorTime = CurrentTime;

	if (LeftHandState.IsHolding() && ShouldDriveTransformForMode(LeftHandState.HoldMode) && IsValid(LeftHandState.HeldActor))
	{
		RemoteAimState.LeftHeldActorLocation = LeftHandState.HeldActor->GetActorLocation();
		RemoteAimState.LeftHeldActorRotation = LeftHandState.HeldActor->GetActorRotation();
		RemoteAimState.bHasLeftHeldActorTransform = true;
	}
	else
	{
		RemoteAimState.bHasLeftHeldActorTransform = false;
	}

	if (RightHandState.IsHolding() && ShouldDriveTransformForMode(RightHandState.HoldMode) && IsValid(RightHandState.HeldActor))
	{
		RemoteAimState.RightHeldActorLocation = RightHandState.HeldActor->GetActorLocation();
		RemoteAimState.RightHeldActorRotation = RightHandState.HeldActor->GetActorRotation();
		RemoteAimState.bHasRightHeldActorTransform = true;
	}
	else
	{
		RemoteAimState.bHasRightHeldActorTransform = false;
	}
}

void UScrubbyGrabSyncComponent::UpdateRemoteObservedHeldActors(float DeltaTime)
{
	if (IsOwnerLocallyControlled() || HasOwnerAuthority())
	{
		return;
	}

	const float InterpSpeed = (HeldActorServerInterpSpeed > 0.0f) ? HeldActorServerInterpSpeed : RemoteAimInterpSpeed;

	if (RemoteAimState.bHasLeftHeldActorTransform)
	{
		const FVector TargetLoc(RemoteAimState.LeftHeldActorLocation);
		if (!bPrevSmoothedHasLeftActor || InterpSpeed <= 0.0f || DeltaTime <= 0.0f)
		{
			SmoothedLeftHeldActorLoc = TargetLoc;
			SmoothedLeftHeldActorRot = RemoteAimState.LeftHeldActorRotation;
		}
		else
		{
			SmoothedLeftHeldActorLoc = FMath::VInterpTo(SmoothedLeftHeldActorLoc, TargetLoc, DeltaTime, InterpSpeed);
			SmoothedLeftHeldActorRot = FMath::RInterpTo(SmoothedLeftHeldActorRot, RemoteAimState.LeftHeldActorRotation, DeltaTime, InterpSpeed);
		}
		bPrevSmoothedHasLeftActor = true;
	}
	else
	{
		bPrevSmoothedHasLeftActor = false;
	}

	if (RemoteAimState.bHasRightHeldActorTransform)
	{
		const FVector TargetLoc(RemoteAimState.RightHeldActorLocation);
		if (!bPrevSmoothedHasRightActor || InterpSpeed <= 0.0f || DeltaTime <= 0.0f)
		{
			SmoothedRightHeldActorLoc = TargetLoc;
			SmoothedRightHeldActorRot = RemoteAimState.RightHeldActorRotation;
		}
		else
		{
			SmoothedRightHeldActorLoc = FMath::VInterpTo(SmoothedRightHeldActorLoc, TargetLoc, DeltaTime, InterpSpeed);
			SmoothedRightHeldActorRot = FMath::RInterpTo(SmoothedRightHeldActorRot, RemoteAimState.RightHeldActorRotation, DeltaTime, InterpSpeed);
		}
		bPrevSmoothedHasRightActor = true;
	}
	else
	{
		bPrevSmoothedHasRightActor = false;
	}

	auto ApplyRemoteWorldPose = [](AActor* HeldActor, const FVector& TargetLoc, const FRotator& TargetRot)
	{
		if (!IsValid(HeldActor))
		{
			return;
		}

		if (!HeldActor->GetActorLocation().Equals(TargetLoc, 0.01f) || !HeldActor->GetActorRotation().Equals(TargetRot, 0.01f))
		{
			HeldActor->SetActorLocationAndRotation(TargetLoc, TargetRot, false, nullptr, ETeleportType::TeleportPhysics);
		}
	};

	if (IsHoldingTwoHanded() && ShouldDriveTransformForMode(LeftHandState.HoldMode))
	{
		AActor* HeldActor = LeftHandState.HeldActor.Get();
		if (bPrevSmoothedHasLeftActor)
		{
			ApplyRemoteWorldPose(HeldActor, SmoothedLeftHeldActorLoc, SmoothedLeftHeldActorRot);
		}
		else if (bPrevSmoothedHasRightActor)
		{
			ApplyRemoteWorldPose(HeldActor, SmoothedRightHeldActorLoc, SmoothedRightHeldActorRot);
		}
		return;
	}

	if (LeftHandState.IsHolding() && ShouldDriveTransformForMode(LeftHandState.HoldMode) && bPrevSmoothedHasLeftActor)
	{
		ApplyRemoteWorldPose(LeftHandState.HeldActor.Get(), SmoothedLeftHeldActorLoc, SmoothedLeftHeldActorRot);
	}

	if (RightHandState.IsHolding() && ShouldDriveTransformForMode(RightHandState.HoldMode) && bPrevSmoothedHasRightActor)
	{
		ApplyRemoteWorldPose(RightHandState.HeldActor.Get(), SmoothedRightHeldActorLoc, SmoothedRightHeldActorRot);
	}
}

void UScrubbyGrabSyncComponent::ApplyServerDrivenTransform(AActor* HeldActor, const FVector& TargetLoc, const FRotator& TargetRot, float DeltaTime) const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	if (!IsValid(HeldActor) || !IsValid(OwnerPawn))
	{
		return;
	}

	FVector ClampedLoc = TargetLoc;
	const FVector PawnLoc = OwnerPawn->GetActorLocation();
	const FVector Offset = ClampedLoc - PawnLoc;
	const float MaxDistSq = FMath::Square(MaxHeldActorDistance);
	if (Offset.SizeSquared() > MaxDistSq)
	{
		ClampedLoc = PawnLoc + Offset.GetSafeNormal() * MaxHeldActorDistance;
	}

	FVector NewLoc = ClampedLoc;
	FRotator NewRot = TargetRot;
	if (HeldActorServerInterpSpeed > 0.0f && DeltaTime > 0.0f)
	{
		NewLoc = FMath::VInterpTo(HeldActor->GetActorLocation(), ClampedLoc, DeltaTime, HeldActorServerInterpSpeed);
		NewRot = FMath::RInterpTo(HeldActor->GetActorRotation(), TargetRot, DeltaTime, HeldActorServerInterpSpeed);
	}

	if (!HeldActor->GetActorLocation().Equals(NewLoc, 0.01f) || !HeldActor->GetActorRotation().Equals(NewRot, 0.01f))
	{
		HeldActor->SetActorLocationAndRotation(NewLoc, NewRot, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UScrubbyGrabSyncComponent::NotifyHeldToolsScrubInput(bool bScrubHeld) const
{
	APawn* OwnerPawn = GetOwnerPawn();
	if (!IsValid(OwnerPawn))
	{
		return;
	}

	AActor* LeftActor = LeftHandState.HeldActor.Get();
	if (IsValid(LeftActor))
	{
		if (UObject* InterfaceObj = FindGrabbableInterfaceObject(LeftActor))
		{
			IScrubbyGrabbableInterface::Execute_OnServerScrubInputChanged(InterfaceObj, OwnerPawn, bScrubHeld);
		}
	}

	AActor* RightActor = RightHandState.HeldActor.Get();
	if (IsValid(RightActor) && RightActor != LeftActor)
	{
		if (UObject* InterfaceObj = FindGrabbableInterfaceObject(RightActor))
		{
			IScrubbyGrabbableInterface::Execute_OnServerScrubInputChanged(InterfaceObj, OwnerPawn, bScrubHeld);
		}
	}
}
