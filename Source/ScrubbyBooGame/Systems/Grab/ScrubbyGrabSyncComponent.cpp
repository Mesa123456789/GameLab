// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Grab/ScrubbyGrabSyncComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicsEngine/PhysicsHandleComponent.h"
#include "ScrubbyBooGame.h"
#include "Shared/ScrubbyGrabbableInterface.h"
#include "Shared/ScrubbyImpactableInterface.h"
#include "Systems/Grab/ScrubbyGrabRegistrySubsystem.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"

DECLARE_CYCLE_STAT(TEXT("GrabSync Tick"), STAT_ScrubbyGrabSyncTick, STATGROUP_ScrubbyBoo);
DECLARE_CYCLE_STAT(TEXT("GrabSync SwingImpacts"), STAT_ScrubbyGrabSwingImpacts, STATGROUP_ScrubbyBoo);

namespace
{
	bool IsPrimitiveSimulatingAnyPhysics(const UPrimitiveComponent* Prim)
	{
		if (!IsValid(Prim))
		{
			return false;
		}

		if (const USkeletalMeshComponent* SkelMesh = Cast<USkeletalMeshComponent>(Prim))
		{
			return SkelMesh->IsAnySimulatingPhysics() || SkelMesh->IsSimulatingPhysics();
		}

		return Prim->IsSimulatingPhysics();
	}

	void RefreshHeldGeometryCacheIfNeeded(const AActor* HeldActor, FScrubbyHeldGeometryCache& Cache)
	{
		if (!IsValid(HeldActor))
		{
			Cache.Reset();
			return;
		}

		if (Cache.CachedActor.Get() == HeldActor)
		{
			return;
		}

		Cache.Reset();
		Cache.CachedActor = const_cast<AActor*>(HeldActor);

		static const FName HeadCleanZoneName(TEXT("HeadCleanZone"));
		static const FName GrabAssistName(TEXT("GrabAssistCollision"));
		static const FName GripPointAName(TEXT("GripPointA"));
		static const FName OverlapProfileName(TEXT("OverlapAllDynamic"));

		for (UActorComponent* Comp : HeldActor->GetComponents())
		{
			if (!IsValid(Comp))
			{
				continue;
			}

			const FName CompName = Comp->GetFName();
			if (USceneComponent* SceneComp = Cast<USceneComponent>(Comp))
			{
				if (CompName == HeadCleanZoneName && !Cache.HeadCleanZoneComp.IsValid())
				{
					Cache.HeadCleanZoneComp = SceneComp;
				}
				else if (CompName == GripPointAName && !Cache.GripPointAComp.IsValid())
				{
					Cache.GripPointAComp = SceneComp;
				}
			}

			if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
			{
				if (CompName == HeadCleanZoneName || CompName == GrabAssistName)
				{
					continue;
				}
				if (Prim->GetCollisionProfileName() == OverlapProfileName)
				{
					continue;
				}
				Cache.SolidPrimitives.Add(Prim);
			}
		}
	}

	FBox ComputeSolidVisualBounds(const AActor* Actor, FScrubbyHeldGeometryCache* GeometryCache = nullptr)
	{
		FBox MeshBounds(ForceInit);
		if (!IsValid(Actor))
		{
			return MeshBounds;
		}

		if (GeometryCache)
		{
			RefreshHeldGeometryCacheIfNeeded(Actor, *GeometryCache);
			for (const TWeakObjectPtr<UPrimitiveComponent>& WeakPrim : GeometryCache->SolidPrimitives)
			{
				if (const UPrimitiveComponent* Prim = WeakPrim.Get())
				{
					const FBox CompBox = Prim->Bounds.GetBox();
					if (CompBox.IsValid)
					{
						MeshBounds += CompBox;
					}
				}
			}
			return MeshBounds.IsValid ? MeshBounds : Actor->GetComponentsBoundingBox(false);
		}

		static const FName HeadCleanZoneName(TEXT("HeadCleanZone"));
		static const FName GrabAssistName(TEXT("GrabAssistCollision"));

		for (UActorComponent* Comp : Actor->GetComponents())
		{
			const UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
			if (!IsValid(Prim))
			{
				continue;
			}

			const FName CompName = Prim->GetFName();
			if (CompName == HeadCleanZoneName || CompName == GrabAssistName)
			{
				continue;
			}

			// Exclude overlap-only trigger volumes so HeadCleanZone / GrabAssist spheres never lift tools off floor stains.
			if (Prim->GetCollisionProfileName() == FName(TEXT("OverlapAllDynamic")))
			{
				continue;
			}

			const FBox CompBox = Prim->Bounds.GetBox();
			if (CompBox.IsValid)
			{
				MeshBounds += CompBox;
			}
		}

		return MeshBounds.IsValid ? MeshBounds : Actor->GetComponentsBoundingBox(false);
	}

	FVector ComputeActorTipWorldLocation(AActor* HeldActor, const APawn* OwnerPawn, FScrubbyHeldGeometryCache* GeometryCache = nullptr)
	{
		if (!IsValid(HeldActor))
		{
			return FVector::ZeroVector;
		}

		if (GeometryCache)
		{
			RefreshHeldGeometryCacheIfNeeded(HeldActor, *GeometryCache);
			if (const USceneComponent* CachedTip = GeometryCache->HeadCleanZoneComp.Get())
			{
				return CachedTip->GetComponentLocation();
			}
		}
		else
		{
			static const FName HeadCleanZoneName(TEXT("HeadCleanZone"));
			for (UActorComponent* Comp : HeldActor->GetComponents())
			{
				if (const USceneComponent* SceneComp = Cast<USceneComponent>(Comp))
				{
					if (SceneComp->GetFName() == HeadCleanZoneName)
					{
						return SceneComp->GetComponentLocation();
					}
				}
			}
		}

		const FBox Bounds = HeldActor->GetComponentsBoundingBox(true);
		if (!Bounds.IsValid)
		{
			return HeldActor->GetActorLocation();
		}

		const FVector BoundsCenter = Bounds.GetCenter();
		const float MaxExtent = Bounds.GetExtent().GetMax();
		if (MaxExtent > 30.0f && IsValid(OwnerPawn))
		{
			const FVector OutwardDir = (BoundsCenter - OwnerPawn->GetActorLocation()).GetSafeNormal();
			return BoundsCenter + (OutwardDir * (MaxExtent * 0.5f));
		}

		return BoundsCenter;
	}

	void ComputeHeldToolShaftEndpoints(AActor* HeldActor, const APawn* OwnerPawn, FVector& OutNearLoc, FVector& OutFarLoc, FVector& OutSolidCenter, FScrubbyHeldGeometryCache* GeometryCache = nullptr)
	{
		OutFarLoc = ComputeActorTipWorldLocation(HeldActor, OwnerPawn, GeometryCache);
		const FBox SolidBounds = ComputeSolidVisualBounds(HeldActor, GeometryCache);
		OutSolidCenter = SolidBounds.IsValid ? SolidBounds.GetCenter() : (IsValid(HeldActor) ? HeldActor->GetActorLocation() : FVector::ZeroVector);

		if (!IsValid(HeldActor))
		{
			OutNearLoc = OutFarLoc;
			return;
		}

		if (GeometryCache)
		{
			if (const USceneComponent* GripPointA = GeometryCache->GripPointAComp.Get())
			{
				OutNearLoc = GripPointA->GetComponentLocation();
				return;
			}
		}
		else
		{
			static const FName GripPointAName(TEXT("GripPointA"));
			for (UActorComponent* Comp : HeldActor->GetComponents())
			{
				if (const USceneComponent* SceneComp = Cast<USceneComponent>(Comp))
				{
					if (SceneComp->GetFName() == GripPointAName)
					{
						OutNearLoc = SceneComp->GetComponentLocation();
						return;
					}
				}
			}
		}

		if (SolidBounds.IsValid && SolidBounds.GetExtent().GetMax() > 25.0f)
		{
			OutNearLoc = OutSolidCenter - (OutFarLoc - OutSolidCenter);
			return;
		}

		OutNearLoc = OutFarLoc;
	}

	bool IsActorOverlappingAnyPawn(UWorld* World, const AActor* CandidateActor)
	{
		if (!World || !IsValid(CandidateActor))
		{
			return false;
		}

		const FBox Bounds = CandidateActor->GetComponentsBoundingBox(true);
		const FVector BoxCenter = Bounds.IsValid ? Bounds.GetCenter() : CandidateActor->GetActorLocation();
		const FVector BoxExtent = Bounds.IsValid
			? (Bounds.GetExtent() + FVector(4.0f)).ComponentMax(FVector(10.0f))
			: FVector(20.0f);

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyDropPawnClearanceCheck), false);
		QueryParams.AddIgnoredActor(CandidateActor);

		return World->OverlapAnyTestByObjectType(
			BoxCenter,
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeBox(BoxExtent),
			QueryParams);
	}

	FVector ComputeWorldGeometrySafeActorLocation(
		UWorld* World,
		const APawn* OwnerPawn,
		AActor* HeldActor,
		const FVector& DesiredActorLoc,
		bool bIncludePawns,
		float PawnProbeRadius,
		float PawnMargin,
		FScrubbyHeldGeometryCache* GeometryCache = nullptr)
	{
		if (!World || !IsValid(OwnerPawn))
		{
			return DesiredActorLoc;
		}

		const FVector SafeAnchor = OwnerPawn->GetActorLocation() + FVector(0.0f, 0.0f, 35.0f);
		FVector SafeActorLoc = DesiredActorLoc;

		if (!IsValid(HeldActor))
		{
			if (bIncludePawns)
			{
				const FVector Delta = SafeActorLoc - SafeAnchor;
				const float Dist = Delta.Size();
				if (Dist >= 1.0f)
				{
					FCollisionQueryParams PawnQuery(SCENE_QUERY_STAT(ScrubbyHeldPawnAntiClip), false);
					PawnQuery.AddIgnoredActor(OwnerPawn);
					FHitResult PawnHit;
					if (World->SweepSingleByObjectType(
						PawnHit,
						SafeAnchor,
						SafeActorLoc,
						FQuat::Identity,
						FCollisionObjectQueryParams(ECC_Pawn),
						FCollisionShape::MakeSphere(FMath::Clamp(PawnProbeRadius, 4.0f, 40.0f)),
						PawnQuery))
					{
						const float SafeDist = FMath::Max(PawnHit.Distance - PawnMargin, 28.0f);
						SafeActorLoc = SafeAnchor + ((Delta / Dist) * FMath::Min(SafeDist, Dist));
					}
				}
			}
			return SafeActorLoc;
		}

		const FVector CurrentActorLoc = HeldActor->GetActorLocation();
		const FBox Bounds = ComputeSolidVisualBounds(HeldActor, GeometryCache);
		const FVector BoundsOffset = Bounds.IsValid ? (Bounds.GetCenter() - CurrentActorLoc) : FVector::ZeroVector;
		const FVector BoundsExtent = Bounds.IsValid ? Bounds.GetExtent() : FVector(12.0f);
		const FVector TipOffset = ComputeActorTipWorldLocation(HeldActor, OwnerPawn, GeometryCache) - CurrentActorLoc;

		FCollisionObjectQueryParams WorldObjParams;
		WorldObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		WorldObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

		FCollisionQueryParams WorldQueryParams(SCENE_QUERY_STAT(ScrubbyHeldWorldAntiClip), false);
		WorldQueryParams.AddIgnoredActor(OwnerPawn);
		WorldQueryParams.AddIgnoredActor(HeldActor);

		// Pass 1: Keep the held item's center on the player's side of walls/furniture.
		const FVector DesiredCenter = SafeActorLoc + BoundsOffset;
		const float WallProbeRadius = FMath::Clamp(BoundsExtent.GetMin() * 0.85f, 8.0f, 22.0f);
		FHitResult WallHit;
		if (World->SweepSingleByObjectType(
			WallHit,
			SafeAnchor,
			DesiredCenter,
			FQuat::Identity,
			WorldObjParams,
			FCollisionShape::MakeSphere(WallProbeRadius),
			WorldQueryParams))
		{
			const FVector SafeCenter = WallHit.Location + (WallHit.ImpactNormal * 4.0f);
			SafeActorLoc = SafeCenter - BoundsOffset;
		}

		// Pass 2: Pull long tools (e.g., BP_Mop, BP_CobwebBroom) back gently along wall/ceiling normals
		// while leaving ~0.5cm ceiling / ~2cm wall clearance so broom heads can still touch cobwebs & corners.
		if (TipOffset.SizeSquared() > FMath::Square(15.0f))
		{
			const FVector TipPos = SafeActorLoc + TipOffset;
			FHitResult TipHit;
			if (World->SweepSingleByObjectType(
				TipHit,
				SafeAnchor,
				TipPos,
				FQuat::Identity,
				WorldObjParams,
				FCollisionShape::MakeSphere(2.0f),
				WorldQueryParams))
			{
				if (TipHit.ImpactNormal.Z < 0.65f)
				{
					const bool bIsCeiling = (TipHit.ImpactNormal.Z < -0.65f);
					const float SurfaceMargin = bIsCeiling ? 0.5f : 2.0f;
					const FVector SafeTipPoint = TipHit.ImpactPoint + (TipHit.ImpactNormal * SurfaceMargin);
					const float PenetrationAlongNormal = FVector::DotProduct(SafeTipPoint - TipPos, TipHit.ImpactNormal);
					if (PenetrationAlongNormal > 0.0f)
					{
						SafeActorLoc += TipHit.ImpactNormal * PenetrationAlongNormal;
					}
				}
			}
		}

		// Pass 3: Rest cleanly on top of the floor (Bounds.Min.Z >= FloorZ + 0.5 cm) so mops still scrub stains without clipping below the floor.
		const FVector PostWallCenter = SafeActorLoc + BoundsOffset;
		const FVector FloorTraceStart(PostWallCenter.X, PostWallCenter.Y, FMath::Max(SafeAnchor.Z, PostWallCenter.Z + 40.0f));
		const FVector FloorTraceEnd = FloorTraceStart - FVector(0.0f, 0.0f, 260.0f);
		FHitResult FloorHit;
		if (World->LineTraceSingleByObjectType(
			FloorHit,
			FloorTraceStart,
			FloorTraceEnd,
			WorldObjParams,
			WorldQueryParams))
		{
			if (FloorHit.ImpactNormal.Z > 0.65f)
			{
				const float ProjectedMinZ = PostWallCenter.Z - BoundsExtent.Z;
				const float MinAllowedZ = FloorHit.ImpactPoint.Z + 0.5f;
				if (ProjectedMinZ < MinAllowedZ)
				{
					SafeActorLoc.Z += (MinAllowedZ - ProjectedMinZ);
				}
			}
		}

		// Pass 4: Optional teammate capsule anti-clip pullback.
		if (bIncludePawns)
		{
			const FVector Delta = SafeActorLoc - SafeAnchor;
			const float Dist = Delta.Size();
			if (Dist >= 1.0f)
			{
				FCollisionQueryParams PawnQuery(SCENE_QUERY_STAT(ScrubbyHeldPawnAntiClip), false);
				PawnQuery.AddIgnoredActor(OwnerPawn);
				PawnQuery.AddIgnoredActor(HeldActor);

				FHitResult PawnHit;
				if (World->SweepSingleByObjectType(
					PawnHit,
					SafeAnchor,
					SafeActorLoc,
					FQuat::Identity,
					FCollisionObjectQueryParams(ECC_Pawn),
					FCollisionShape::MakeSphere(FMath::Clamp(PawnProbeRadius, 4.0f, 40.0f)),
					PawnQuery))
				{
					const float SafeDist = FMath::Max(PawnHit.Distance - PawnMargin, 28.0f);
					SafeActorLoc = SafeAnchor + ((Delta / Dist) * FMath::Min(SafeDist, Dist));
				}
			}
		}

		return SafeActorLoc;
	}
}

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
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LeftReachPulseTimerHandle);
		World->GetTimerManager().ClearTimer(RightReachPulseTimerHandle);
	}
	bLocalEmptyReachLeft = false;
	bLocalEmptyReachRight = false;

	for (const FScrubbyDeferredPawnRestore& Entry : DeferredPawnRestores)
	{
		if (UPrimitiveComponent* Prim = Entry.Primitive.Get())
		{
			if (bDisableHeldActorSolidCollision)
			{
				Prim->SetCollisionResponseToChannel(ECC_Pawn, Entry.SavedPawnResponse);
			}
		}
	}
	DeferredPawnRestores.Reset();

	if (HasOwnerAuthority())
	{
		ForceDropAll();
	}

	CleanupAllTrackedPhysics();

	Super::EndPlay(EndPlayReason);
}

void UScrubbyGrabSyncComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UScrubbyGrabSyncComponent_TickComponent);
	SCOPE_CYCLE_COUNTER(STAT_ScrubbyGrabSyncTick);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float SafeDeltaTime = FMath::Min(DeltaTime, MaxTickDeltaTime);

	if (!bLocalSetupReady)
	{
		TryInitializeLocalPlayer();
	}

	if (UWorld* World = GetWorld())
	{
		if (!DeferredPawnRestores.IsEmpty())
		{
			const double Now = World->GetTimeSeconds();
			for (int32 Index = DeferredPawnRestores.Num() - 1; Index >= 0; --Index)
			{
				FScrubbyDeferredPawnRestore& Entry = DeferredPawnRestores[Index];
				UPrimitiveComponent* Prim = Entry.Primitive.Get();
				AActor* ReleasedActor = Entry.ReleasedActor.Get();
				if (!IsValid(Prim) || !IsValid(ReleasedActor))
				{
					DeferredPawnRestores.RemoveAtSwap(Index);
					continue;
				}

				if (Now < Entry.NextCheckTime)
				{
					continue;
				}
				Entry.NextCheckTime = Now + 0.1;

				if (Now >= Entry.ExpireTime || !IsActorOverlappingAnyPawn(World, ReleasedActor))
				{
					if (bDisableHeldActorSolidCollision)
					{
						Prim->SetCollisionResponseToChannel(ECC_Pawn, Entry.SavedPawnResponse);
					}
					DeferredPawnRestores.RemoveAtSwap(Index);
				}
			}
		}

		// Keep locally held items pulled clear of walls, ceilings, and floors on first-person view BEFORE syncing transforms to server/remote clients.
		if (IsOwnerLocallyControlled() && bPreventDropWallPenetration)
		{
			const APawn* OwnerPawn = GetOwnerPawn();
			if (IsValid(OwnerPawn))
			{
				auto ApplyLocalWorldAntiClip = [&](EScrubbyHandSide Hand, FScrubbyLocalAntiClipState& ClipState)
				{
					const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
					if (!HandState.IsHolding() || !ShouldDriveTransformForMode(HandState.HoldMode) || !IsValid(HandState.HeldActor))
					{
						ClipState.Reset();
						return;
					}

					AActor* HeldActor = HandState.HeldActor.Get();
					USceneComponent* RootComp = HeldActor->GetRootComponent();
					USceneComponent* AttachParent = RootComp ? RootComp->GetAttachParent() : nullptr;
					if (!IsValid(RootComp) || !IsValid(AttachParent))
					{
						ClipState.Reset();
						return;
					}

					const FVector CurrentRelLoc = RootComp->GetRelativeLocation();
					if (!ClipState.bHasState || ClipState.LastAttachParent.Get() != AttachParent)
					{
						ClipState.LastAttachParent = AttachParent;
						ClipState.LastAppliedLocalOffset = FVector::ZeroVector;
						ClipState.LastPostClampRelLocation = CurrentRelLoc;
						ClipState.SmoothedWorldPullback = FVector::ZeroVector;
						ClipState.bHasState = true;
					}

					const FVector BaseRelLoc = CurrentRelLoc.Equals(ClipState.LastPostClampRelLocation, 0.5f)
						? (CurrentRelLoc - ClipState.LastAppliedLocalOffset)
						: CurrentRelLoc;

					const FTransform ParentTM = AttachParent->GetComponentTransform();
					const FVector DesiredWorldLoc = ParentTM.TransformPosition(BaseRelLoc);
					const FVector OwnerLoc = OwnerPawn->GetActorLocation();
					FScrubbyHeldGeometryCache& GeoCache = (Hand == EScrubbyHandSide::Left) ? LeftGeometryCache : RightGeometryCache;

					FVector SafeWorldLoc;
					if (ClipState.bHasEvaluatedSafeLoc
						&& ClipState.LastEvaluatedHeldActor.Get() == HeldActor
						&& DesiredWorldLoc.Equals(ClipState.LastEvaluatedDesiredWorldLoc, 0.25f)
						&& OwnerLoc.Equals(ClipState.LastEvaluatedOwnerLoc, 0.25f))
					{
						SafeWorldLoc = ClipState.LastSafeWorldLoc;
					}
					else
					{
						SafeWorldLoc = ComputeWorldGeometrySafeActorLocation(
							World,
							OwnerPawn,
							HeldActor,
							DesiredWorldLoc,
							false,
							HeldPawnPullbackRadius,
							HeldPawnPullbackMargin,
							&GeoCache);
						ClipState.LastEvaluatedHeldActor = HeldActor;
						ClipState.LastEvaluatedDesiredWorldLoc = DesiredWorldLoc;
						ClipState.LastEvaluatedOwnerLoc = OwnerLoc;
						ClipState.LastSafeWorldLoc = SafeWorldLoc;
						ClipState.bHasEvaluatedSafeLoc = true;
					}

					const FVector TargetWorldPullback = SafeWorldLoc - DesiredWorldLoc;
					if (TargetWorldPullback.SizeSquared() >= ClipState.SmoothedWorldPullback.SizeSquared())
					{
						ClipState.SmoothedWorldPullback = TargetWorldPullback;
					}
					else
					{
						ClipState.SmoothedWorldPullback = FMath::VInterpTo(ClipState.SmoothedWorldPullback, TargetWorldPullback, SafeDeltaTime, 22.0f);
					}

					const FVector FinalWorldLoc = DesiredWorldLoc + ClipState.SmoothedWorldPullback;
					const FVector FinalRelLoc = ParentTM.InverseTransformPosition(FinalWorldLoc);
					if (!CurrentRelLoc.Equals(FinalRelLoc, 0.05f))
					{
						RootComp->SetRelativeLocation(FinalRelLoc, false, nullptr, ETeleportType::TeleportPhysics);
					}

					ClipState.LastAppliedLocalOffset = FinalRelLoc - BaseRelLoc;
					ClipState.LastPostClampRelLocation = FinalRelLoc;
				};

				ApplyLocalWorldAntiClip(EScrubbyHandSide::Left, LocalClipLeft);
				if (!IsHoldingTwoHanded())
				{
					ApplyLocalWorldAntiClip(EScrubbyHandSide::Right, LocalClipRight);
				}
				else
				{
					LocalClipRight.Reset();
				}
			}
		}
	}

	if (HasOwnerAuthority())
	{
		ClampServerPhysicsDragVelocities();
		UpdateServerDrivenHeldActors(SafeDeltaTime);
		if (bEnableHeldSwingImpacts)
		{
			UpdateServerHeldSwingImpacts(DeltaTime);
		}
	}
	else if (IsOwnerLocallyControlled())
	{
		AutoSubmitClientHeldActorTransforms();
	}

	if (IsOwnerLocallyControlled())
	{
		UpdateLocalEmptyReachAndVisuals(SafeDeltaTime);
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
				SmoothedLeftLocation = FMath::VInterpTo(SmoothedLeftLocation, TargetLeftLoc, SafeDeltaTime, RemoteAimInterpSpeed);
				SmoothedLeftRotation = FMath::RInterpTo(SmoothedLeftRotation, RemoteAimState.LeftHandRotation, SafeDeltaTime, RemoteAimInterpSpeed);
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
				SmoothedRightLocation = FMath::VInterpTo(SmoothedRightLocation, TargetRightLoc, SafeDeltaTime, RemoteAimInterpSpeed);
				SmoothedRightRotation = FMath::RInterpTo(SmoothedRightRotation, RemoteAimState.RightHandRotation, SafeDeltaTime, RemoteAimInterpSpeed);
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
			SmoothedAimPitch = FMath::FInterpTo(SmoothedAimPitch, RemoteAimState.AimPitch, SafeDeltaTime, RemoteAimInterpSpeed);
		}

		if (!HasOwnerAuthority())
		{
			UpdateRemoteObservedHeldActors(SafeDeltaTime);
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

	if (Hand == EScrubbyHandSide::Left)
	{
		bHasSentLeftActorTransform = false;
		bHasSentLeftDragTarget = false;
	}
	else
	{
		bHasSentRightActorTransform = false;
		bHasSentRightDragTarget = false;
	}

	if (HasOwnerAuthority())
	{
		Server_RequestGrab_Implementation(Hand, TargetActor, TargetComponent, RequestedHoldMode);
	}
	else if (IsOwnerLocallyControlled())
	{
		if (!TargetActor->GetIsReplicated())
		{
			UE_LOG(LogScrubbyBooGame, Warning,
				TEXT("Client %s attempted to grab non-replicated actor %s — Server_RequestGrab will receive nullptr! Enable Replicates on this Blueprint."),
				*GetNameSafe(GetOwner()), *GetNameSafe(TargetActor));
		}
		Server_RequestGrab(Hand, TargetActor, TargetComponent, RequestedHoldMode);
	}
}

void UScrubbyGrabSyncComponent::RequestRelease(EScrubbyHandSide Hand)
{
	if (Hand == EScrubbyHandSide::Left)
	{
		bLocalEmptyReachLeft = false;
		bHasSentLeftActorTransform = false;
		bHasSentLeftDragTarget = false;
		LeftGeometryCache.Reset();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(LeftReachPulseTimerHandle);
		}
	}
	else
	{
		bLocalEmptyReachRight = false;
		bHasSentRightActorTransform = false;
		bHasSentRightDragTarget = false;
		RightGeometryCache.Reset();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RightReachPulseTimerHandle);
		}
	}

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
	if (IsOwnerLocallyControlled())
	{
		if (Hand == EScrubbyHandSide::Left)
		{
			bLocalEmptyReachLeft = bReaching;
		}
		else
		{
			bLocalEmptyReachRight = bReaching;
		}
	}

	if (HasOwnerAuthority())
	{
		Server_SetReaching_Implementation(Hand, bReaching);
	}
	else if (IsOwnerLocallyControlled())
	{
		Server_SetReaching(Hand, bReaching);
	}
}

void UScrubbyGrabSyncComponent::TriggerEmptyReachPulse(EScrubbyHandSide Hand, float Duration)
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	RequestSetReaching(Hand, true);

	if (UWorld* World = GetWorld())
	{
		const float EffectiveDuration = FMath::Max((Duration > 0.0f) ? Duration : DefaultEmptyReachPulseDuration, 0.05f);
		FTimerHandle& Handle = (Hand == EScrubbyHandSide::Left) ? LeftReachPulseTimerHandle : RightReachPulseTimerHandle;
		FTimerDelegate Delegate;
		Delegate.BindUObject(this, &UScrubbyGrabSyncComponent::HandleEmptyReachPulseExpired, Hand);
		World->GetTimerManager().SetTimer(Handle, Delegate, EffectiveDuration, false);
	}
}

void UScrubbyGrabSyncComponent::HandleEmptyReachPulseExpired(EScrubbyHandSide Hand)
{
	if (Hand == EScrubbyHandSide::Left)
	{
		bLocalEmptyReachLeft = false;
	}
	else
	{
		bLocalEmptyReachRight = false;
	}

	if (!IsHandHolding(Hand))
	{
		RequestSetReaching(Hand, false);
	}
}

bool UScrubbyGrabSyncComponent::GetLocalReachVisualState(
	EScrubbyHandSide Hand,
	FVector& OutWorldStart,
	FVector& OutWorldEnd,
	float& OutExtendAlpha,
	bool& bOutIsHolding) const
{
	const bool bIsLeft = (Hand == EScrubbyHandSide::Left);
	OutWorldStart = bIsLeft ? CachedLeftReachStart : CachedRightReachStart;
	OutWorldEnd = bIsLeft ? CachedLeftReachEnd : CachedRightReachEnd;
	OutExtendAlpha = bIsLeft ? LeftLocalReachAlpha : RightLocalReachAlpha;
	bOutIsHolding = IsHandHolding(Hand);

	if (OutWorldStart.IsZero() && OutWorldEnd.IsZero())
	{
		FRotator DummyRot;
		float DummyPitch = 0.0f;
		ComputeCameraReachEndpoints(Hand, OutWorldStart, OutWorldEnd, DummyRot, DummyPitch);
	}

	if (bOutIsHolding)
	{
		const FScrubbyHandSyncState& State = GetConstHandState(Hand);
		if (IsValid(State.HeldComponent))
		{
			OutWorldEnd = State.HeldComponent->GetComponentLocation();
		}
		else if (IsValid(State.HeldActor))
		{
			OutWorldEnd = State.HeldActor->GetActorLocation();
		}
	}

	return OutExtendAlpha > KINDA_SMALL_NUMBER;
}

bool UScrubbyGrabSyncComponent::ComputeCameraReachEndpoints(
	EScrubbyHandSide Hand,
	FVector& OutStart,
	FVector& OutEnd,
	FRotator& OutAimRot,
	float& OutAimPitch) const
{
	const APawn* OwnerPawn = GetOwnerPawn();
	const AController* Controller = OwnerPawn ? OwnerPawn->GetController() : nullptr;
	const UWorld* World = GetWorld();
	if (!OwnerPawn || !Controller || !World)
	{
		return false;
	}

	FVector ViewLoc = FVector::ZeroVector;
	FRotator ViewRot = FRotator::ZeroRotator;
	Controller->GetPlayerViewPoint(ViewLoc, ViewRot);

	const FVector Forward = ViewRot.Vector();
	const FVector Right = FRotationMatrix(ViewRot).GetUnitAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(ViewRot).GetUnitAxis(EAxis::Z);
	const float SideSign = (Hand == EScrubbyHandSide::Left) ? -1.0f : 1.0f;

	OutStart = ViewLoc + (Forward * 18.0f) + (Right * (EmptyReachSideOffset * SideSign)) + (Up * EmptyReachVerticalOffset);
	FVector TargetPoint = ViewLoc + (Forward * EmptyReachDistance) + (Right * (EmptyReachSideOffset * 0.5f * SideSign)) + (Up * (EmptyReachVerticalOffset * 0.5f));

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyEmptyReachTrace), false);
	QueryParams.AddIgnoredActor(OwnerPawn);

	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, ViewLoc, ViewLoc + (Forward * EmptyReachDistance), ECC_Visibility, QueryParams))
	{
		TargetPoint = Hit.ImpactPoint;
	}

	OutEnd = TargetPoint;
	OutAimRot = (TargetPoint - OutStart).GetSafeNormal().Rotation();
	OutAimPitch = FRotator::NormalizeAxis(ViewRot.Pitch);
	return true;
}

void UScrubbyGrabSyncComponent::UpdateLocalEmptyReachAndVisuals(float DeltaTime)
{
	auto UpdateHandVisual = [this, DeltaTime](
		EScrubbyHandSide Hand,
		bool& bLocalReachFlag,
		float& InOutAlpha,
		FVector& OutStart,
		FVector& OutEnd,
		FRotator& OutRot,
		float& OutPitch) -> bool
	{
		const FScrubbyHandSyncState& State = GetConstHandState(Hand);
		if (State.IsHolding())
		{
			bLocalReachFlag = false;
		}

		const bool bWantsStretch = State.IsHolding() || State.bIsReaching || bLocalReachFlag;
		const float TargetAlpha = bWantsStretch ? 1.0f : 0.0f;
		InOutAlpha = (EmptyReachInterpSpeed > 0.0f && DeltaTime > 0.0f)
			? FMath::FInterpTo(InOutAlpha, TargetAlpha, DeltaTime, EmptyReachInterpSpeed)
			: TargetAlpha;

		ComputeCameraReachEndpoints(Hand, OutStart, OutEnd, OutRot, OutPitch);

		if (State.IsHolding())
		{
			if (IsValid(State.HeldComponent))
			{
				OutEnd = State.HeldComponent->GetComponentLocation();
			}
			else if (IsValid(State.HeldActor))
			{
				OutEnd = State.HeldActor->GetActorLocation();
			}
		}

		return !State.IsHolding() && (State.bIsReaching || bLocalReachFlag);
	};

	FRotator LeftRot = FRotator::ZeroRotator;
	FRotator RightRot = FRotator::ZeroRotator;
	float AimPitch = 0.0f;

	const bool bLeftEmptyReaching = UpdateHandVisual(
		EScrubbyHandSide::Left, bLocalEmptyReachLeft, LeftLocalReachAlpha,
		CachedLeftReachStart, CachedLeftReachEnd, LeftRot, AimPitch);

	const bool bRightEmptyReaching = UpdateHandVisual(
		EScrubbyHandSide::Right, bLocalEmptyReachRight, RightLocalReachAlpha,
		CachedRightReachStart, CachedRightReachEnd, RightRot, AimPitch);

	if (bAutoSubmitEmptyReachTargets && (bLeftEmptyReaching || bRightEmptyReaching))
	{
		// Only auto-submit empty-reach IK when the other hand is not already driven by BP holding logic.
		const bool bHasLeft = bLeftEmptyReaching || LeftHandState.IsHolding();
		const bool bHasRight = bRightEmptyReaching || RightHandState.IsHolding();
		const FVector LeftTarget = LeftHandState.IsHolding() && IsValid(LeftHandState.HeldActor)
			? LeftHandState.HeldActor->GetActorLocation()
			: CachedLeftReachEnd;
		const FVector RightTarget = RightHandState.IsHolding() && IsValid(RightHandState.HeldActor)
			? RightHandState.HeldActor->GetActorLocation()
			: CachedRightReachEnd;

		SubmitLocalHoldTargets(bHasLeft, LeftTarget, LeftRot, bHasRight, RightTarget, RightRot, AimPitch);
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

	const bool bAnyEmptyReaching = bLocalEmptyReachLeft || bLocalEmptyReachRight;
	if (!LeftHandState.IsHolding() && !RightHandState.IsHolding() && !LeftHandState.bIsReaching && !RightHandState.bIsReaching && !bAnyEmptyReaching)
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

	// If Blueprint Event Tick submits false for a hand that is currently empty-air reaching,
	// fill in the camera-ray reach target instead of wiping RemoteAimState to false.
	if (!bHasLeft && !LeftHandState.IsHolding() && (LeftHandState.bIsReaching || bLocalEmptyReachLeft))
	{
		FVector ReachStart = FVector::ZeroVector;
		FVector ReachEnd = FVector::ZeroVector;
		FRotator ReachRot = FRotator::ZeroRotator;
		float ComputedPitch = AimPitch;
		if (ComputeCameraReachEndpoints(EScrubbyHandSide::Left, ReachStart, ReachEnd, ReachRot, ComputedPitch))
		{
			bHasLeft = true;
			LeftLoc = ReachEnd;
			LeftRot = ReachRot;
			AimPitch = ComputedPitch;
		}
	}

	if (!bHasRight && !RightHandState.IsHolding() && (RightHandState.bIsReaching || bLocalEmptyReachRight))
	{
		FVector ReachStart = FVector::ZeroVector;
		FVector ReachEnd = FVector::ZeroVector;
		FRotator ReachRot = FRotator::ZeroRotator;
		float ComputedPitch = AimPitch;
		if (ComputeCameraReachEndpoints(EScrubbyHandSide::Right, ReachStart, ReachEnd, ReachRot, ComputedPitch))
		{
			bHasRight = true;
			RightLoc = ReachEnd;
			RightRot = ReachRot;
			AimPitch = ComputedPitch;
		}
	}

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
	const double EffectiveSendRate = FMath::Max(HoldTargetSendRateHz, HeldActorTransformSendRateHz);
	const double MinInterval = 1.0 / FMath::Max(EffectiveSendRate, 1.0);
	double& LastSendTime = (Hand == EScrubbyHandSide::Left) ? LastLeftActorTransformSendTime : LastRightActorTransformSendTime;
	if (LastSendTime >= 0.0 && (CurrentTime - LastSendTime) < MinInterval)
	{
		return;
	}

	const FVector_NetQuantize10 QuantizedLoc(ActorLocation);
	if (HasOwnerAuthority())
	{
		LastSendTime = CurrentTime;
		Server_UpdateHeldActorTransform_Implementation(Hand, QuantizedLoc, ActorRotation);
	}
	else
	{
		FVector& LastSentLoc = (Hand == EScrubbyHandSide::Left) ? LastSentLeftActorLoc : LastSentRightActorLoc;
		FRotator& LastSentRot = (Hand == EScrubbyHandSide::Left) ? LastSentLeftActorRot : LastSentRightActorRot;
		bool& bHasSent = (Hand == EScrubbyHandSide::Left) ? bHasSentLeftActorTransform : bHasSentRightActorTransform;

		const bool bNegligibleDelta = bHasSent
			&& FVector(QuantizedLoc).Equals(LastSentLoc, 0.1f)
			&& ActorRotation.Equals(LastSentRot, 0.25f);
		if (bNegligibleDelta && LastSendTime >= 0.0 && (CurrentTime - LastSendTime) < 0.25)
		{
			return;
		}

		LastSendTime = CurrentTime;
		LastSentLoc = FVector(QuantizedLoc);
		LastSentRot = ActorRotation;
		bHasSent = true;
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

	FVector& LastSentLoc = (Hand == EScrubbyHandSide::Left) ? LastSentLeftDragLoc : LastSentRightDragLoc;
	FRotator& LastSentRot = (Hand == EScrubbyHandSide::Left) ? LastSentLeftDragRot : LastSentRightDragRot;
	bool& bHasSent = (Hand == EScrubbyHandSide::Left) ? bHasSentLeftDragTarget : bHasSentRightDragTarget;

	const bool bNegligibleDelta = bHasSent
		&& FVector(QuantizedLoc).Equals(LastSentLoc, 0.1f)
		&& TargetRotation.Equals(LastSentRot, 0.25f);
	if (bNegligibleDelta && LastSendTime >= 0.0 && (CurrentTime - LastSendTime) < 0.25)
	{
		return;
	}

	LastSendTime = CurrentTime;
	LastSentLoc = FVector(QuantizedLoc);
	LastSentRot = TargetRotation;
	bHasSent = true;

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

	if (!bAllowSamePlayerTwoHandGrab
		&& (LeftHandState.HeldActor.Get() == CandidateActor || RightHandState.HeldActor.Get() == CandidateActor))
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
		auto IsOtherPawnHoldingCandidate = [OwnerPawn, CandidateActor](const APawn* OtherPawn) -> bool
		{
			if (!IsValid(OtherPawn) || OtherPawn == OwnerPawn)
			{
				return false;
			}

			if (const UScrubbyGrabSyncComponent* OtherGrab = OtherPawn->FindComponentByClass<UScrubbyGrabSyncComponent>())
			{
				return OtherGrab->GetHeldActor(EScrubbyHandSide::Left) == CandidateActor
					|| OtherGrab->GetHeldActor(EScrubbyHandSide::Right) == CandidateActor;
			}
			return false;
		};

		if (const AGameStateBase* GS = World->GetGameState())
		{
			for (const APlayerState* PS : GS->PlayerArray)
			{
				if (PS && IsOtherPawnHoldingCandidate(PS->GetPawn()))
				{
					return false;
				}
			}
		}
		else
		{
			for (TActorIterator<APawn> It(World); It; ++It)
			{
				if (IsOtherPawnHoldingCandidate(*It))
				{
					return false;
				}
			}
		}
	}

	return true;
}

FVector UScrubbyGrabSyncComponent::ComputeSafeHeldLocation(FVector DesiredWorldLocation, AActor* HeldActor, float ProbeRadius) const
{
	FScrubbyHeldGeometryCache* MatchingCache = nullptr;
	if (IsValid(HeldActor))
	{
		if (LeftHandState.HeldActor.Get() == HeldActor)
		{
			MatchingCache = const_cast<FScrubbyHeldGeometryCache*>(&LeftGeometryCache);
		}
		else if (RightHandState.HeldActor.Get() == HeldActor)
		{
			MatchingCache = const_cast<FScrubbyHeldGeometryCache*>(&RightGeometryCache);
		}
	}

	return ComputeWorldGeometrySafeActorLocation(
		GetWorld(),
		GetOwnerPawn(),
		HeldActor,
		DesiredWorldLocation,
		bPreventHeldClipIntoOtherPawns,
		ProbeRadius,
		HeldPawnPullbackMargin,
		MatchingCache);
}

void UScrubbyGrabSyncComponent::OnRep_LeftHandState()
{
	bHasSentLeftActorTransform = false;
	bHasSentLeftDragTarget = false;
	if (LeftHandState.IsHolding())
	{
		LastLeftActorTransformSendTime = -1.0;
		LastLeftPhysicsDragSendTime = -1.0;
		LastHostActorMirrorTime = -1.0;
	}
	else
	{
		LeftGeometryCache.Reset();
	}
	SyncHeldActorPhysicsForHand(EScrubbyHandSide::Left, LeftHandState);
	OnHandStateChanged.Broadcast(EScrubbyHandSide::Left, LeftHandState);
}

void UScrubbyGrabSyncComponent::OnRep_RightHandState()
{
	bHasSentRightActorTransform = false;
	bHasSentRightDragTarget = false;
	if (RightHandState.IsHolding())
	{
		LastRightActorTransformSendTime = -1.0;
		LastRightPhysicsDragSendTime = -1.0;
		LastHostActorMirrorTime = -1.0;
	}
	else
	{
		RightGeometryCache.Reset();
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

	if (const ACharacter* OwnerChar = Cast<ACharacter>(OwnerPawn))
	{
		if (const UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement())
		{
			if (MoveComp->MovementMode == MOVE_None)
			{
				Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Cannot grab while ragdolled."));
				return;
			}
		}
	}

	if (const UScrubbyDurabilityComponent* DurComp = OwnerPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (DurComp->IsSoulDetached())
		{
			Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Cannot grab while in Spirit Form."));
			return;
		}
	}

	if (!IsValid(TargetActor) || TargetActor == OwnerPawn)
	{
		UE_LOG(LogScrubbyBooGame, Warning, TEXT("Grab rejected for %s: Invalid grab target (%s)."),
			*OwnerPawn->GetName(), *GetNameSafe(TargetActor));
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
		UE_LOG(LogScrubbyBooGame, Warning, TEXT("Grab rejected for %s on %s: out of reach (dist=%.1f, max=%.1f)."),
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
			UE_LOG(LogScrubbyBooGame, Warning, TEXT("Grab rejected for %s on %s: target refused grab (Interface=%s)."),
				*OwnerPawn->GetName(), *TargetActor->GetName(), *InterfaceObj->GetName());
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
		UE_LOG(LogScrubbyBooGame, Warning, TEXT("Grab rejected for %s on %s: already held by another player."), *OwnerPawn->GetName(), *TargetActor->GetName());
		Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Already held by another player."));
		return;
	}

	const EScrubbyHandSide OtherHand = (Hand == EScrubbyHandSide::Left) ? EScrubbyHandSide::Right : EScrubbyHandSide::Left;
	const FScrubbyHandSyncState& OtherState = GetConstHandState(OtherHand);
	if (!bAllowSamePlayerTwoHandGrab && OtherState.IsHolding() && OtherState.HeldActor.Get() == TargetActor)
	{
		Client_NotifyGrabRejected(Hand, TargetActor, TEXT("Already held in other hand."));
		return;
	}

	// Release any previous hold on this hand first before acquiring the new target.
	ReleaseHandOnServer(Hand);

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
		if (DragComp && IsPrimitiveSimulatingAnyPhysics(DragComp))
		{
			if (UPhysicsHandleComponent* Handle = EnsureServerPhysicsHandle(Hand))
			{
				if (USkeletalMeshComponent* DragSkel = Cast<USkeletalMeshComponent>(DragComp))
				{
					FName TargetBone = NAME_None;
					if (IsValid(OwnerPawn))
					{
						const FVector TraceStart = OwnerPawn->GetPawnViewLocation();
						const FVector TraceEnd = TraceStart + (OwnerPawn->GetBaseAimRotation().Vector() * (MaxGrabReachDistance * 1.6f));
						FHitResult BoneHit;
						FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(ScrubbyRagdollBoneGrab), false, OwnerPawn);
						if (DragSkel->LineTraceComponent(BoneHit, TraceStart, TraceEnd, TraceParams) && !BoneHit.BoneName.IsNone())
						{
							if (DragSkel->IsSimulatingPhysics(BoneHit.BoneName))
							{
								TargetBone = BoneHit.BoneName;
							}
						}

						if (TargetBone.IsNone())
						{
							const FName ClosestBone = DragSkel->FindClosestBone(TraceStart + (OwnerPawn->GetBaseAimRotation().Vector() * FMath::Min(MaxGrabReachDistance * 0.6f, 120.0f)));
							if (!ClosestBone.IsNone() && DragSkel->IsSimulatingPhysics(ClosestBone))
							{
								TargetBone = ClosestBone;
							}
						}
					}

					if (TargetBone.IsNone())
					{
						static const FName PelvisName(TEXT("pelvis"));
						if (DragSkel->DoesSocketExist(PelvisName) && DragSkel->IsSimulatingPhysics(PelvisName))
						{
							TargetBone = PelvisName;
						}
						else if (DragSkel->GetNumBones() > 0)
						{
							const FName RootBone = DragSkel->GetBoneName(0);
							if (DragSkel->IsSimulatingPhysics(RootBone))
							{
								TargetBone = RootBone;
							}
						}
					}

					HandState.GrabBoneName = TargetBone;
					const FVector BoneLoc = !TargetBone.IsNone()
						? DragSkel->GetBoneLocation(TargetBone)
						: DragSkel->GetComponentLocation();
					DragSkel->WakeRigidBody(TargetBone);
					Handle->GrabComponentAtLocation(DragSkel, TargetBone, BoneLoc);
					HandState.HeldComponent = DragSkel;
				}
				else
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
	FVector GrabbedLocation = GrabbedComp->GetComponentLocation();
	if (const USkeletalMeshComponent* DragSkel = Cast<USkeletalMeshComponent>(GrabbedComp))
	{
		if (!HandState.GrabBoneName.IsNone())
		{
			GrabbedLocation = DragSkel->GetBoneLocation(HandState.GrabBoneName);
		}
	}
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

void UScrubbyGrabSyncComponent::Multicast_OnHeldItemImpact_Implementation(
	AActor* SwungActor,
	AActor* HitActor,
	FVector_NetQuantize10 ImpactLocation,
	FVector_NetQuantize10 SwingVelocity,
	float SwingSpeed,
	float SwingArcDistance,
	EScrubbyImpactTargetKind TargetKind)
{
	FScrubbySwingImpactInfo Info;
	Info.SwungActor = SwungActor;
	Info.InstigatorPawn = GetOwnerPawn();
	Info.HitActor = HitActor;
	Info.ImpactLocation = FVector(ImpactLocation);
	Info.SwingVelocity = FVector(SwingVelocity);
	Info.SwingSpeed = SwingSpeed;
	Info.SwingArcDistance = SwingArcDistance;
	Info.TargetKind = TargetKind;

	OnHeldItemImpact.Broadcast(Info);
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

UObject* UScrubbyGrabSyncComponent::FindImpactableInterfaceObject(AActor* TargetActor)
{
	if (!IsValid(TargetActor))
	{
		return nullptr;
	}

	if (TargetActor->Implements<UScrubbyImpactableInterface>())
	{
		return TargetActor;
	}

	for (UActorComponent* Component : TargetActor->GetComponents())
	{
		if (IsValid(Component) && Component->Implements<UScrubbyImpactableInterface>())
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

	if (IsValid(PreferredComponent) && PreferredComponent->GetOwner() == TargetActor && IsPrimitiveSimulatingAnyPhysics(PreferredComponent))
	{
		return PreferredComponent;
	}

	if (UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(TargetActor->GetRootComponent()))
	{
		if (IsPrimitiveSimulatingAnyPhysics(RootPrim))
		{
			return RootPrim;
		}
	}

	for (UActorComponent* Comp : TargetActor->GetComponents())
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp))
		{
			if (IsPrimitiveSimulatingAnyPhysics(Prim))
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
		UObject* InterfaceObj = FindGrabbableInterfaceObject(HeldActor);
		const bool bHasGrabbableInterface = (InterfaceObj != nullptr);
		const bool bManagesOwnPhysics = bHasGrabbableInterface
			&& IScrubbyGrabbableInterface::Execute_ManagesOwnHeldPhysics(InterfaceObj);

		for (UActorComponent* Comp : HeldActor->GetComponents())
		{
			UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Comp);
			if (!IsValid(Prim))
			{
				continue;
			}

			const bool bIsMovableRoot = (Prim == HeldActor->GetRootComponent()) && (Prim->Mobility == EComponentMobility::Movable);
			const TWeakObjectPtr<UPrimitiveComponent> WeakPrim(Prim);
			if (!bManagesOwnPhysics && bDisableHeldActorPhysics)
			{
				if (!SavedPhysicsStates.Contains(WeakPrim))
				{
					// Grabbable actors (e.g. BP_Garbage or tools) may have Blueprint-disabled physics a frame early
					// before RequestGrab arrives; guarantee a movable root always restores SimulatePhysics on release.
					const bool bShouldRestorePhysics = Prim->IsSimulatingPhysics() || bIsMovableRoot;
					SavedPhysicsStates.Add(WeakPrim, bShouldRestorePhysics);
				}
				if (Prim->IsSimulatingPhysics())
				{
					Prim->SetSimulatePhysics(false);
				}
			}

			if (!bManagesOwnPhysics && bDisableHeldActorSolidCollision)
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
				else if (bIsMovableRoot && !SavedCollisionEnabledStates.Contains(WeakPrim))
				{
					SavedCollisionEnabledStates.Add(WeakPrim, ECollisionEnabled::QueryAndPhysics);
				}

				// Clear any deferred pawn-collision restore pending on this primitive so re-grabbing preserves its original response.
				ECollisionResponse DeferredOriginalPawnResp = ECR_Block;
				bool bHadDeferredRestore = false;
				for (int32 Index = DeferredPawnRestores.Num() - 1; Index >= 0; --Index)
				{
					if (DeferredPawnRestores[Index].Primitive.Get() == Prim)
					{
						DeferredOriginalPawnResp = DeferredPawnRestores[Index].SavedPawnResponse;
						bHadDeferredRestore = true;
						DeferredPawnRestores.RemoveAtSwap(Index);
					}
				}

				const ECollisionResponse CurrentPawnResp = Prim->GetCollisionResponseToChannel(ECC_Pawn);
				if (bHadDeferredRestore)
				{
					if (!SavedPawnCollisionResponses.Contains(WeakPrim))
					{
						SavedPawnCollisionResponses.Add(WeakPrim, DeferredOriginalPawnResp);
					}
					Prim->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
				}
				else if (CurrentPawnResp == ECR_Block)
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

	if (ReleasedActor->GetAttachParentActor() != nullptr)
	{
		ReleasedActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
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

	UObject* ReleaseInterfaceObj = FindGrabbableInterfaceObject(ReleasedActor);
	const bool bManagesOwnPhysics = ReleaseInterfaceObj
		&& IScrubbyGrabbableInterface::Execute_ManagesOwnHeldPhysics(ReleaseInterfaceObj);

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

		if (bManagesOwnPhysics)
		{
			continue;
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
				UWorld* World = GetWorld();
				if (SavedPawnResp == ECR_Block && World && IsActorOverlappingAnyPawn(World, ReleasedActor))
				{
					// Defer restoring pawn blocking while overlapping a player capsule (e.g., dropped nose-to-the-wall)
					// so Chaos never pinches the prop straight through the wall into the void.
					FScrubbyDeferredPawnRestore Entry;
					Entry.Primitive = Prim;
					Entry.ReleasedActor = ReleasedActor;
					Entry.SavedPawnResponse = SavedPawnResp;
					const double Now = World->GetTimeSeconds();
					Entry.NextCheckTime = Now + 0.1;
					Entry.ExpireTime = Now + 2.0;
					DeferredPawnRestores.Add(Entry);
				}
				else
				{
					Prim->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnResp);
				}
			}
		}

		bool bWasSimulating = false;
		if (SavedPhysicsStates.RemoveAndCopyValue(WeakPrim, bWasSimulating))
		{
			if (bWasSimulating && bDisableHeldActorPhysics)
			{
				Prim->SetSimulatePhysics(true);
				Prim->WakeRigidBody();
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

	if (ReleasedActor->GetAttachParentActor() == OwnerPawn)
	{
		ReleasedActor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}

	const FVector CurrentActorLoc = ReleasedActor->GetActorLocation();
	const FBox Bounds = ComputeSolidVisualBounds(ReleasedActor);
	const FVector BoundsCenter = Bounds.IsValid ? Bounds.GetCenter() : CurrentActorLoc;
	const FVector BoundsExtent = Bounds.IsValid ? Bounds.GetExtent() : FVector(12.0f);
	const FVector BoundsOffset = BoundsCenter - CurrentActorLoc;

	const FVector SafeAnchor = OwnerPawn->GetActorLocation() + FVector(0.0f, 0.0f, 25.0f);
	FVector TargetCenter = BoundsCenter;

	FCollisionObjectQueryParams WorldObjParams;
	WorldObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	WorldObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyDropDepenetration), false);
	QueryParams.AddIgnoredActor(ReleasedActor);
	QueryParams.AddIgnoredActor(OwnerPawn);

	// Step 1: Always sweep outward from the player's chest (inside the room) to TargetCenter so objects
	// that already poked completely past a thin wall or floor into the void get snapped safely back inside.
	const float SweepRadius = FMath::Clamp(BoundsExtent.GetMin() * 0.85f, 8.0f, 22.0f);
	FHitResult WallHit;
	if (World->SweepSingleByObjectType(
		WallHit,
		SafeAnchor,
		TargetCenter,
		FQuat::Identity,
		WorldObjParams,
		FCollisionShape::MakeSphere(SweepRadius),
		QueryParams))
	{
		TargetCenter = WallHit.Location + (WallHit.ImpactNormal * 6.0f);
	}

	// Step 2: Enforce floor clearance so the item rests cleanly above the floor rather than dropping below it.
	const FVector FloorTraceStart(TargetCenter.X, TargetCenter.Y, FMath::Max(SafeAnchor.Z, TargetCenter.Z + 40.0f));
	const FVector FloorTraceEnd = FloorTraceStart - FVector(0.0f, 0.0f, 260.0f);
	FHitResult FloorHit;
	if (World->LineTraceSingleByObjectType(
		FloorHit,
		FloorTraceStart,
		FloorTraceEnd,
		WorldObjParams,
		QueryParams))
	{
		if (FloorHit.ImpactNormal.Z > 0.65f)
		{
			const float MinCenterZ = FloorHit.ImpactPoint.Z + BoundsExtent.Z + 3.0f;
			if (TargetCenter.Z < MinCenterZ)
			{
				TargetCenter.Z = MinCenterZ;
			}
		}
	}

	// Step 3: World-axis bounding-box overlap check; pull toward SafeAnchor until clear.
	const FCollisionShape BoxShape = FCollisionShape::MakeBox((BoundsExtent * 0.85f).ComponentMax(FVector(6.0f)));
	if (World->OverlapAnyTestByObjectType(TargetCenter, FQuat::Identity, WorldObjParams, BoxShape, QueryParams))
	{
		const FVector StartCenter = TargetCenter;
		bool bFoundClear = false;
		for (int32 Step = 1; Step <= 5; ++Step)
		{
			const float Alpha = static_cast<float>(Step) * 0.2f;
			const FVector CandidateCenter = FMath::Lerp(StartCenter, SafeAnchor, Alpha);
			if (!World->OverlapAnyTestByObjectType(CandidateCenter, FQuat::Identity, WorldObjParams, BoxShape, QueryParams))
			{
				TargetCenter = CandidateCenter;
				bFoundClear = true;
				break;
			}
		}

		if (!bFoundClear)
		{
			TargetCenter = SafeAnchor;
		}
	}

	const FVector FinalActorLoc = TargetCenter - BoundsOffset;
	if (!CurrentActorLoc.Equals(FinalActorLoc, 0.05f))
	{
		ReleasedActor->SetActorLocation(FinalActorLoc, false, nullptr, ETeleportType::TeleportPhysics);
	}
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

void UScrubbyGrabSyncComponent::ClampServerPhysicsDragVelocities()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	auto ClampSingleHand = [this](EScrubbyHandSide Hand)
	{
		const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
		if (!HandState.IsHolding() || HandState.HoldMode != EScrubbyHoldMode::PhysicsDrag)
		{
			return;
		}

		UPhysicsHandleComponent* Handle = GetServerPhysicsHandle(Hand);
		UPrimitiveComponent* GrabbedComp = Handle ? Handle->GetGrabbedComponent() : nullptr;
		if (!IsValid(GrabbedComp) || !GrabbedComp->IsSimulatingPhysics(HandState.GrabBoneName))
		{
			return;
		}

		if (MaxPhysicsDragLinearSpeed > 0.0f)
		{
			const FVector CurLinVel = GrabbedComp->GetPhysicsLinearVelocity(HandState.GrabBoneName);
			if (CurLinVel.SizeSquared() > FMath::Square(MaxPhysicsDragLinearSpeed))
			{
				GrabbedComp->SetPhysicsLinearVelocity(CurLinVel.GetSafeNormal() * MaxPhysicsDragLinearSpeed, false, HandState.GrabBoneName);
			}
		}

		if (MaxPhysicsDragAngularSpeedDeg > 0.0f)
		{
			const FVector CurAngVelDeg = GrabbedComp->GetPhysicsAngularVelocityInDegrees(HandState.GrabBoneName);
			if (CurAngVelDeg.SizeSquared() > FMath::Square(MaxPhysicsDragAngularSpeedDeg))
			{
				GrabbedComp->SetPhysicsAngularVelocityInDegrees(CurAngVelDeg.GetSafeNormal() * MaxPhysicsDragAngularSpeedDeg, false, HandState.GrabBoneName);
			}
		}
	};

	ClampSingleHand(EScrubbyHandSide::Left);
	ClampSingleHand(EScrubbyHandSide::Right);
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
		FVector MirrorLoc = LeftHandState.HeldActor->GetActorLocation();
		if (bPreventDropWallPenetration || bPreventHeldClipIntoOtherPawns)
		{
			MirrorLoc = ComputeSafeHeldLocation(MirrorLoc, LeftHandState.HeldActor.Get(), HeldPawnPullbackRadius);
		}
		RemoteAimState.LeftHeldActorLocation = MirrorLoc;
		RemoteAimState.LeftHeldActorRotation = LeftHandState.HeldActor->GetActorRotation();
		RemoteAimState.bHasLeftHeldActorTransform = true;
	}
	else
	{
		RemoteAimState.bHasLeftHeldActorTransform = false;
	}

	if (RightHandState.IsHolding() && ShouldDriveTransformForMode(RightHandState.HoldMode) && IsValid(RightHandState.HeldActor))
	{
		FVector MirrorLoc = RightHandState.HeldActor->GetActorLocation();
		if (bPreventDropWallPenetration || bPreventHeldClipIntoOtherPawns)
		{
			MirrorLoc = ComputeSafeHeldLocation(MirrorLoc, RightHandState.HeldActor.Get(), HeldPawnPullbackRadius);
		}
		RemoteAimState.RightHeldActorLocation = MirrorLoc;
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

	if (bPreventDropWallPenetration || bPreventHeldClipIntoOtherPawns)
	{
		ClampedLoc = ComputeSafeHeldLocation(ClampedLoc, HeldActor, HeldPawnPullbackRadius);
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

void UScrubbyGrabSyncComponent::ResetSwingTrackingForHand(EScrubbyHandSide Hand)
{
	FScrubbyHandSwingFilter& HandFilter = (Hand == EScrubbyHandSide::Left) ? LeftSwingFilter : RightSwingFilter;
	HandFilter.ResetSamples();

	if (Hand == EScrubbyHandSide::Left)
	{
		PrevLeftSwingActor.Reset();
		PrevLeftSwingTipLocation = FVector::ZeroVector;
		LeftSwingStartTime = -1.0;
		bHasPrevLeftSwingTip = false;
	}
	else
	{
		PrevRightSwingActor.Reset();
		PrevRightSwingTipLocation = FVector::ZeroVector;
		RightSwingStartTime = -1.0;
		bHasPrevRightSwingTip = false;
	}
}

FVector UScrubbyGrabSyncComponent::ComputeHeldSwingTipLocation(AActor* HeldActor, const APawn* OwnerPawn)
{
	return ComputeActorTipWorldLocation(HeldActor, OwnerPawn);
}

void UScrubbyGrabSyncComponent::UpdateServerHeldSwingImpacts(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UScrubbyGrabSyncComponent_UpdateServerHeldSwingImpacts);
	SCOPE_CYCLE_COUNTER(STAT_ScrubbyGrabSwingImpacts);

	UWorld* World = GetWorld();
	APawn* OwnerPawn = GetOwnerPawn();
	if (!World || !IsValid(OwnerPawn) || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();

	// Periodically prune stale per-target cooldown entries.
	for (auto It = RecentSwingHitTimes.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid() || (CurrentTime - It->Value) > static_cast<double>(SwingImpactCooldownSeconds * 2.0f))
		{
			It.RemoveCurrent();
		}
	}

	UScrubbyGrabRegistrySubsystem* Registry = World->GetSubsystem<UScrubbyGrabRegistrySubsystem>();

	const float SafeDeltaTime = FMath::Min(DeltaTime, MaxTickDeltaTime);
	const bool bIsHitchFrame = (DeltaTime > MaxSwingValidDeltaTime);
	const float DecayFactor = FMath::Exp(-SafeDeltaTime / FMath::Max(SwingArcDecaySeconds, 0.03f));
	const FVector OwnerBodyVelocity = OwnerPawn->GetVelocity();
	TSet<AActor*> SlowPushedThisFrame;

	auto ProcessHandSwing = [&](EScrubbyHandSide Hand)
	{
		const FScrubbyHandSyncState& HandState = GetConstHandState(Hand);
		if (!HandState.IsHolding() || !ShouldDriveTransformForMode(HandState.HoldMode) || !IsValid(HandState.HeldActor))
		{
			ResetSwingTrackingForHand(Hand);
			return;
		}

		AActor* HeldActor = HandState.HeldActor.Get();
		TWeakObjectPtr<AActor>& PrevActorSlot = (Hand == EScrubbyHandSide::Left) ? PrevLeftSwingActor : PrevRightSwingActor;
		FVector& PrevTipSlot = (Hand == EScrubbyHandSide::Left) ? PrevLeftSwingTipLocation : PrevRightSwingTipLocation;
		double& StartTimeSlot = (Hand == EScrubbyHandSide::Left) ? LeftSwingStartTime : RightSwingStartTime;
		bool& bHasPrevSlot = (Hand == EScrubbyHandSide::Left) ? bHasPrevLeftSwingTip : bHasPrevRightSwingTip;
		FScrubbyHandSwingFilter& HandFilter = (Hand == EScrubbyHandSide::Left) ? LeftSwingFilter : RightSwingFilter;
		FScrubbyHeldGeometryCache& GeoCache = (Hand == EScrubbyHandSide::Left) ? LeftGeometryCache : RightGeometryCache;
		double& LastSlowPushTimeSlot = (Hand == EScrubbyHandSide::Left) ? LastLeftSlowPushSweepTime : LastRightSlowPushSweepTime;
		const bool bAllowSlowPushSweepThisTick = (LastSlowPushTimeSlot < 0.0) || ((CurrentTime - LastSlowPushTimeSlot) >= 0.04);
		bool bDidSlowPushSweep = false;

		FVector NearLoc = FVector::ZeroVector;
		FVector FarLoc = FVector::ZeroVector;
		FVector SolidCenter = FVector::ZeroVector;
		ComputeHeldToolShaftEndpoints(HeldActor, OwnerPawn, NearLoc, FarLoc, SolidCenter, &GeoCache);

		if (!bHasPrevSlot || PrevActorSlot.Get() != HeldActor)
		{
			PrevActorSlot = HeldActor;
			PrevTipSlot = FarLoc;
			StartTimeSlot = CurrentTime;
			bHasPrevSlot = true;
			HandFilter.ResetSamples();
			return;
		}

		const bool bLongTool = FVector::DistSquared(NearLoc, FarLoc) > FMath::Square(35.0f);
		const int32 NumSamples = bLongTool ? 3 : 1;

		FVector SampleLocations[3];
		float SampleRadii[3];
		if (bLongTool)
		{
			// Order Tip -> MidShaft -> NearShaft so fastest contact point wins per frame.
			SampleLocations[0] = FarLoc;
			SampleRadii[0] = SwingSweepRadius;
			SampleLocations[1] = FMath::Lerp(NearLoc, FarLoc, 0.65f);
			SampleRadii[1] = ShaftSweepRadius;
			SampleLocations[2] = FMath::Lerp(NearLoc, FarLoc, 0.30f);
			SampleRadii[2] = ShaftSweepRadius;
		}
		else
		{
			SampleLocations[0] = SolidCenter;
			SampleRadii[0] = SwingSweepRadius;
			HandFilter.Samples[1].Reset();
			HandFilter.Samples[2].Reset();
		}

		const bool bInGracePeriod = (CurrentTime - StartTimeSlot) < static_cast<double>(SwingGraceAfterGrabSeconds);

		FCollisionObjectQueryParams ObjectQueryParams;
		ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);
		ObjectQueryParams.AddObjectTypesToQuery(ECC_PhysicsBody);

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyHeldShaftSweep), false);
		QueryParams.AddIgnoredActor(OwnerPawn);
		QueryParams.AddIgnoredActor(HeldActor);

		for (int32 SampleIdx = 0; SampleIdx < NumSamples; ++SampleIdx)
		{
			FScrubbyShaftSampleState& Sample = HandFilter.Samples[SampleIdx];
			const FVector CurLoc = SampleLocations[SampleIdx];

			if (!Sample.bInitialized)
			{
				Sample.PrevLoc = CurLoc;
				Sample.SmoothedRelVel = FVector::ZeroVector;
				Sample.SmoothedWorldVel = FVector::ZeroVector;
				Sample.LastRelDir = FVector::ZeroVector;
				Sample.AccumulatedRelArc = 0.0f;
				Sample.bInitialized = true;
				continue;
			}

			if (bInGracePeriod)
			{
				Sample.PrevLoc = CurLoc;
				Sample.SmoothedRelVel = FVector::ZeroVector;
				Sample.SmoothedWorldVel = FVector::ZeroVector;
				Sample.LastRelDir = FVector::ZeroVector;
				Sample.AccumulatedRelArc = 0.0f;
				continue;
			}

			const FVector DeltaSample = CurLoc - Sample.PrevLoc;
			if (bIsHitchFrame || DeltaSample.SizeSquared() > FMath::Square(MaxSwingStepDistance))
			{
				// Host hitch or packet teleport spike: re-anchor cleanly so latency snaps never trigger fake ghost/prop slingshots.
				Sample.PrevLoc = CurLoc;
				Sample.SmoothedRelVel = FVector::ZeroVector;
				Sample.SmoothedWorldVel = FVector::ZeroVector;
				Sample.LastRelDir = FVector::ZeroVector;
				Sample.AccumulatedRelArc = 0.0f;
				continue;
			}

			const FVector RawWorldVel = DeltaSample / SafeDeltaTime;
			const FVector RawRelVel = RawWorldVel - OwnerBodyVelocity;
			const FVector RelStep = RawRelVel * SafeDeltaTime;
			const float RelStepDist = RelStep.Size();

			// Dampen accumulated arc whenever swing direction reverses so micro-jitter never passes MinSwingArcDistance.
			if (RelStepDist > 0.25f)
			{
				const FVector RelDir = RelStep / RelStepDist;
				if (!Sample.LastRelDir.IsNearlyZero() && FVector::DotProduct(RelDir, Sample.LastRelDir) < -0.25f)
				{
					Sample.AccumulatedRelArc *= 0.25f;
				}
				Sample.LastRelDir = RelDir;
			}

			Sample.AccumulatedRelArc = (Sample.AccumulatedRelArc * DecayFactor) + RelStepDist;
			Sample.SmoothedRelVel = FMath::VInterpTo(Sample.SmoothedRelVel, RawRelVel, SafeDeltaTime, 16.0f);
			Sample.SmoothedWorldVel = FMath::VInterpTo(Sample.SmoothedWorldVel, RawWorldVel, SafeDeltaTime, 14.0f);

			const FVector SwingVelocity = Sample.SmoothedRelVel;
			const float SwingSpeed = SwingVelocity.Size();
			const float SwingArc = Sample.AccumulatedRelArc;
			const bool bIsRealSwing = (SwingSpeed >= SwingImpactMinSpeed) && (SwingArc >= MinSwingArcDistance);

			if (bIsRealSwing)
			{
				TArray<FHitResult> Hits;
				if (World->SweepMultiByObjectType(
					Hits,
					Sample.PrevLoc,
					CurLoc,
					FQuat::Identity,
					ObjectQueryParams,
					FCollisionShape::MakeSphere(SampleRadii[SampleIdx]),
					QueryParams))
				{
					const float SpeedDenom = FMath::Max(SwingImpactMaxSpeed - SwingImpactMinSpeed, 1.0f);
					const float SpeedAlpha = FMath::Clamp((SwingSpeed - SwingImpactMinSpeed) / SpeedDenom, 0.0f, 1.0f);

					for (const FHitResult& Hit : Hits)
					{
						AActor* HitActor = Hit.GetActor();
						if (!IsValid(HitActor) || HitActor == OwnerPawn || HitActor == HeldActor)
						{
							continue;
						}

						if (const double* LastHitTime = RecentSwingHitTimes.Find(HitActor))
						{
							if ((CurrentTime - *LastHitTime) < static_cast<double>(SwingImpactCooldownSeconds))
							{
								continue;
							}
						}

						if (Registry && Registry->GetTotalHoldCount(HitActor) > 0)
						{
							UObject* ImpactInterfaceObj = FindImpactableInterfaceObject(HitActor);
							if (!ImpactInterfaceObj)
							{
								continue;
							}
						}

						RecentSwingHitTimes.Add(HitActor, CurrentTime);

						EScrubbyImpactTargetKind TargetKind = EScrubbyImpactTargetKind::Prop;
						if (const APawn* HitPawn = Cast<APawn>(HitActor))
						{
							TargetKind = HitPawn->IsPlayerControlled()
								? EScrubbyImpactTargetKind::Ally
								: EScrubbyImpactTargetKind::Enemy;
						}

						const FVector ImpactLoc = Hit.ImpactPoint.IsNearlyZero() ? CurLoc : FVector(Hit.ImpactPoint);

						FScrubbySwingImpactInfo ImpactInfo;
						ImpactInfo.SwungActor = HeldActor;
						ImpactInfo.InstigatorPawn = OwnerPawn;
						ImpactInfo.HitActor = HitActor;
						ImpactInfo.ImpactLocation = ImpactLoc;
						ImpactInfo.SwingVelocity = SwingVelocity;
						ImpactInfo.SwingSpeed = SwingSpeed;
						ImpactInfo.SwingArcDistance = SwingArc;
						ImpactInfo.TargetKind = TargetKind;

						bool bHandledByTarget = false;
						if (UObject* ImpactInterfaceObj = FindImpactableInterfaceObject(HitActor))
						{
							bHandledByTarget = IScrubbyImpactableInterface::Execute_OnServerToolSwingImpact(ImpactInterfaceObj, ImpactInfo);
						}
						else if (UPrimitiveComponent* HitComp = Hit.GetComponent())
						{
							if (HitComp->IsSimulatingPhysics())
							{
								const float Mass = FMath::Max(HitComp->GetMass(), 1.0f);
								const float HeavyScale = FMath::Clamp(12.0f / Mass, 0.28f, 1.0f);
								const float DeltaSpeed = FMath::Lerp(PropBonkMinDeltaSpeed, PropBonkMaxDeltaSpeed, SpeedAlpha) * HeavyScale;

								FVector PushDir = SwingVelocity.GetSafeNormal();
								PushDir.Z = FMath::Clamp(PushDir.Z, 0.05f, 0.25f);
								PushDir.Normalize();

								HitComp->WakeRigidBody(Hit.BoneName);
								HitComp->AddImpulseAtLocation(PushDir * DeltaSpeed * Mass, ImpactLoc, Hit.BoneName);

								const FVector PostVel = HitComp->GetPhysicsLinearVelocity(Hit.BoneName);
								if (PostVel.SizeSquared() > FMath::Square(MaxPropPostHitSpeed))
								{
									HitComp->SetPhysicsLinearVelocity(PostVel.GetSafeNormal() * MaxPropPostHitSpeed, false, Hit.BoneName);
								}
								bHandledByTarget = true;
							}
						}

						if (bHandledByTarget)
						{
							if (bEmitNoiseOnSwingImpact && SwingImpactNoiseLoudness > 0.0f)
							{
								const float NoiseLoudness = SwingImpactNoiseLoudness * FMath::Lerp(0.45f, 1.0f, SpeedAlpha);
								UAISense_Hearing::ReportNoiseEvent(
									World,
									ImpactLoc,
									NoiseLoudness,
									OwnerPawn,
									SwingImpactNoiseMaxRange,
									NAME_None);
							}

							Multicast_OnHeldItemImpact(
								HeldActor,
								HitActor,
								ImpactLoc,
								SwingVelocity,
								SwingSpeed,
								SwingArc,
								TargetKind);
						}
					}
				}
			}
			else if (bAllowSlowPushSweepThisTick
				&& (Sample.SmoothedWorldVel.SizeSquared2D() > FMath::Square(18.0f)
					|| OwnerBodyVelocity.SizeSquared2D() > FMath::Square(18.0f)
					|| DeltaSample.SizeSquared() > 0.04f))
			{
				bDidSlowPushSweep = true;
				// Continuous smooth slow push along the entire tool shaft and tip without discrete LaunchCharacter steps.
				auto ApplyGentlePushToTarget = [&](AActor* HitActor, UPrimitiveComponent* HitComp, FName BoneName, const FVector& ImpactLoc)
				{
					if (!IsValid(HitActor) || HitActor == OwnerPawn || HitActor == HeldActor || SlowPushedThisFrame.Contains(HitActor))
					{
						return;
					}

					if (const double* LastHitTime = RecentSwingHitTimes.Find(HitActor))
					{
						if ((CurrentTime - *LastHitTime) < static_cast<double>(SwingImpactCooldownSeconds))
						{
							return;
						}
					}

					FVector PokeDir = Sample.SmoothedWorldVel;
					PokeDir.Z = 0.0f;
					if (PokeDir.SizeSquared() < FMath::Square(12.0f))
					{
						PokeDir = OwnerBodyVelocity;
						PokeDir.Z = 0.0f;
					}
					if (PokeDir.IsNearlyZero())
					{
						PokeDir = HitActor->GetActorLocation() - OwnerPawn->GetActorLocation();
						PokeDir.Z = 0.0f;
					}
					if (PokeDir.IsNearlyZero())
					{
						return;
					}
					PokeDir.Normalize();

					const float MotionSpeed = FMath::Max(Sample.SmoothedWorldVel.Size2D(), OwnerBodyVelocity.Size2D());

					if (AScrubbyPlayerBase* HitPlayer = Cast<AScrubbyPlayerBase>(HitActor))
					{
						if (HitPlayer->IsRagdolled())
						{
							return;
						}
						SlowPushedThisFrame.Add(HitActor);
						const float StrengthScale = FMath::Clamp(MotionSpeed / 300.0f, 0.45f, 1.0f);
						HitPlayer->ServerApplySoftBrushJiggle(PokeDir, StrengthScale);
					}
					else if (Cast<ACharacter>(HitActor) != nullptr)
					{
						// Do not slide non-player character capsules (e.g. ghosts) on gentle tool contact; only real swings stun/knockback.
						return;
					}
					else if (IsValid(HitComp) && HitComp->IsSimulatingPhysics() && (!Registry || Registry->GetTotalHoldCount(HitActor) == 0))
					{
						SlowPushedThisFrame.Add(HitActor);
						const float Mass = FMath::Max(HitComp->GetMass(), 1.0f);
						const float HeavyScale = FMath::Clamp(10.0f / Mass, 0.25f, 1.0f);
						const float TargetPropSpeed = FMath::Clamp(MotionSpeed * 0.75f, 65.0f, MaxSlowPushPropSpeed) * HeavyScale;

						const FVector CurVel = HitComp->GetPhysicsLinearVelocity(BoneName);
						const float CurAlong = FVector::DotProduct(FVector(CurVel.X, CurVel.Y, 0.0f), PokeDir);
						if (CurAlong < TargetPropSpeed)
						{
							const float NextAlong = FMath::FInterpTo(CurAlong, TargetPropSpeed, SafeDeltaTime, 12.0f);
							const float DeltaVel = NextAlong - CurAlong;
							HitComp->WakeRigidBody(BoneName);
							HitComp->AddImpulseAtLocation(PokeDir * DeltaVel * Mass, ImpactLoc, BoneName);

							const FVector PostVel = HitComp->GetPhysicsLinearVelocity(BoneName);
							if (PostVel.SizeSquared() > FMath::Square(MaxSlowPushPropSpeed))
							{
								HitComp->SetPhysicsLinearVelocity(PostVel.GetSafeNormal() * MaxSlowPushPropSpeed, false, BoneName);
							}
						}
					}
				};

				const FCollisionShape ProbeShape = FCollisionShape::MakeSphere(SampleRadii[SampleIdx]);
				if (DeltaSample.SizeSquared() > 0.01f)
				{
					TArray<FHitResult> Hits;
					if (World->SweepMultiByObjectType(Hits, Sample.PrevLoc, CurLoc, FQuat::Identity, ObjectQueryParams, ProbeShape, QueryParams))
					{
						for (const FHitResult& Hit : Hits)
						{
							const FVector ImpactLoc = Hit.ImpactPoint.IsNearlyZero() ? CurLoc : FVector(Hit.ImpactPoint);
							ApplyGentlePushToTarget(Hit.GetActor(), Hit.GetComponent(), Hit.BoneName, ImpactLoc);
						}
					}
				}
				else
				{
					TArray<FOverlapResult> Overlaps;
					if (World->OverlapMultiByObjectType(Overlaps, CurLoc, FQuat::Identity, ObjectQueryParams, ProbeShape, QueryParams))
					{
						for (const FOverlapResult& Overlap : Overlaps)
						{
							ApplyGentlePushToTarget(Overlap.GetActor(), Overlap.GetComponent(), NAME_None, CurLoc);
						}
					}
				}
			}

			Sample.PrevLoc = CurLoc;
		}

		if (bDidSlowPushSweep)
		{
			LastSlowPushTimeSlot = CurrentTime;
		}

		PrevTipSlot = FarLoc;
	};

	ProcessHandSwing(EScrubbyHandSide::Left);
	if (!IsHoldingTwoHanded())
	{
		ProcessHandSwing(EScrubbyHandSide::Right);
	}
	else
	{
		ResetSwingTrackingForHand(EScrubbyHandSide::Right);
	}
}
