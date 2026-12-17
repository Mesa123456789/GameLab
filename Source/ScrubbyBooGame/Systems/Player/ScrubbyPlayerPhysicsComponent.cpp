// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Player/ScrubbyPlayerPhysicsComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "ScrubbyBooGame.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"

DECLARE_CYCLE_STAT(TEXT("PlayerPhysics Tick"), STAT_ScrubbyPlayerPhysicsTick, STATGROUP_ScrubbyBoo);

UScrubbyPlayerPhysicsComponent::UScrubbyPlayerPhysicsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	UpperBodyDynamicBones = {
		FName(TEXT("spine_01")),
		FName(TEXT("spine_03")),
		FName(TEXT("spine_05")),
		FName(TEXT("head"))
	};

	LeftArmDynamicBones = {
		FName(TEXT("clavicle_l")),
		FName(TEXT("upperarm_l")),
		FName(TEXT("lowerarm_l")),
		FName(TEXT("hand_l"))
	};

	RightArmDynamicBones = {
		FName(TEXT("clavicle_r")),
		FName(TEXT("upperarm_r")),
		FName(TEXT("lowerarm_r")),
		FName(TEXT("hand_r"))
	};

	DampableUpperBodyBones = {
		FName(TEXT("spine_01")),
		FName(TEXT("spine_03")),
		FName(TEXT("spine_05")),
		FName(TEXT("head")),
		FName(TEXT("upperarm_l")),
		FName(TEXT("upperarm_r")),
		FName(TEXT("hand_l")),
		FName(TEXT("hand_r"))
	};
}

void UScrubbyPlayerPhysicsComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const AActor* OwnerActor = GetOwner())
	{
		PrevActorLocation = OwnerActor->GetActorLocation();
		PrevActorYaw = OwnerActor->GetActorRotation().Yaw;
	}
}

void UScrubbyPlayerPhysicsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UScrubbyPlayerPhysicsComponent_TickComponent);
	SCOPE_CYCLE_COUNTER(STAT_ScrubbyPlayerPhysicsTick);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = OwnerChar ? OwnerChar->GetMesh() : nullptr;
	if (!IsValid(OwnerChar) || !IsValid(Mesh))
	{
		return;
	}

	if (!bHasInitializedPhysics)
	{
		InitializeUpperBodyPhysics();
	}

	const FVector CurrentLoc = OwnerChar->GetActorLocation();
	const float CurrentYaw = OwnerChar->GetActorRotation().Yaw;

	if (bFullRagdollActive)
	{
		PrevActorLocation = CurrentLoc;
		PrevActorYaw = CurrentYaw;
		bPrevIsCrouched = OwnerChar->bIsCrouched;
		RemoteThrottleAccumulator = 0.0f;
		return;
	}

	float EffectiveDeltaTime = DeltaTime;
	if (!OwnerChar->IsLocallyControlled() && !OwnerChar->HasAuthority() && RemoteOffscreenTickInterval > 0.0f)
	{
		bool bShouldThrottle = !Mesh->WasRecentlyRendered(0.25f);
		if (!bShouldThrottle)
		{
			if (const UWorld* World = GetWorld())
			{
				if (const APlayerController* LocalPC = World->GetFirstPlayerController())
				{
					FVector ViewLoc = FVector::ZeroVector;
					FRotator ViewRot = FRotator::ZeroRotator;
					LocalPC->GetPlayerViewPoint(ViewLoc, ViewRot);
					if (FVector::DistSquared(ViewLoc, CurrentLoc) > FMath::Square(RemoteFullRateDistanceCm))
					{
						bShouldThrottle = true;
					}
				}
			}
		}

		if (bShouldThrottle)
		{
			RemoteThrottleAccumulator += DeltaTime;
			if (RemoteThrottleAccumulator < RemoteOffscreenTickInterval)
			{
				return;
			}
			EffectiveDeltaTime = RemoteThrottleAccumulator;
			RemoteThrottleAccumulator = 0.0f;
		}
		else
		{
			RemoteThrottleAccumulator = 0.0f;
		}
	}

	const float SafeDeltaTime = FMath::Max(EffectiveDeltaTime, 1.0e-4f);
	const float YawDelta = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurrentYaw);
	const float YawRateDegPerSec = YawDelta / SafeDeltaTime;

	UpdateHeadLook(OwnerChar, Mesh, EffectiveDeltaTime, YawRateDegPerSec);

	if (bManageUpperBodyPhysics)
	{
		UpdateDynamicUpperBodyPhysics(OwnerChar, Mesh, EffectiveDeltaTime, YawRateDegPerSec);
	}

	PrevActorLocation = CurrentLoc;
	PrevActorYaw = CurrentYaw;
	bPrevIsCrouched = OwnerChar->bIsCrouched;
}

void UScrubbyPlayerPhysicsComponent::ReinitializeUpperBodyPhysics()
{
	bHasInitializedPhysics = false;
	LastSimulatingBodyCount = -1;
	LastAppliedFlopAlpha = -1.0f;
	InitializeUpperBodyPhysics();
}

void UScrubbyPlayerPhysicsComponent::SetFullRagdollActive(bool bActive)
{
	if (bFullRagdollActive == bActive)
	{
		return;
	}

	bFullRagdollActive = bActive;

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	UPhysicalAnimationComponent* PhysAnim = CachedPhysicalAnimComp.Get();
	if (!PhysAnim && OwnerChar)
	{
		PhysAnim = OwnerChar->FindComponentByClass<UPhysicalAnimationComponent>();
		CachedPhysicalAnimComp = PhysAnim;
	}

	if (bFullRagdollActive)
	{
		BonkFlopRemaining = 0.0f;
		SpikeDampRemaining = 0.0f;

		if (IsValid(PhysAnim))
		{
			PhysAnim->SetSkeletalMeshComponent(nullptr);
			PhysAnim->SetComponentTickEnabled(false);
		}
		return;
	}

	if (IsValid(PhysAnim))
	{
		PhysAnim->SetComponentTickEnabled(true);
	}

	ReinitializeUpperBodyPhysics();
	LastSimulatingBodyCount = -1;
	LastAppliedFlopAlpha = -1.0f;

	if (OwnerChar)
	{
		if (USkeletalMeshComponent* Mesh = OwnerChar->GetMesh())
		{
			const FName EffectiveSpineRoot = !SpineRootBoneName.IsNone() ? SpineRootBoneName : FName(TEXT("spine_01"));
			Mesh->SetAllBodiesBelowSimulatePhysics(EffectiveSpineRoot, true, false);
			Mesh->SetAllBodiesBelowPhysicsBlendWeight(EffectiveSpineRoot, IdleUpperBodyPhysicsWeight, false, false);
		}
	}

	CurrentFlopAlpha = 0.85f;
	SpikeDampRemaining = 0.25f;
	BonkFlopRemaining = 0.0f;
}

void UScrubbyPlayerPhysicsComponent::ApplyUpperBodyBonkImpulse(FVector WorldImpulseVelocity, float FlopBoostDuration)
{
	if (bFullRagdollActive)
	{
		return;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = OwnerChar ? OwnerChar->GetMesh() : nullptr;
	if (!IsValid(OwnerChar) || !IsValid(Mesh))
	{
		return;
	}

	if (!bHasInitializedPhysics)
	{
		InitializeUpperBodyPhysics();
	}

	BonkFlopRemaining = FMath::Max(BonkFlopRemaining, FMath::Max(FlopBoostDuration, 0.05f));
	SpikeDampRemaining = 0.0f;
	CurrentFlopAlpha = 1.0f;

	FVector ClampedVel = WorldImpulseVelocity;
	if (ClampedVel.SizeSquared() > FMath::Square(MaxBonkHeadLinearSpeed))
	{
		ClampedVel = ClampedVel.GetSafeNormal() * MaxBonkHeadLinearSpeed;
	}

	const FVector VelDir = ClampedVel.GetSafeNormal();
	const FVector SpinAxis = FVector::CrossProduct(FVector::UpVector, VelDir).GetSafeNormal();
	const float AngSpeedDeg = FMath::Min(ClampedVel.Size() * 1.15f, MaxBonkHeadAngularSpeedDeg);
	const FVector AngVelDeg = SpinAxis.IsNearlyZero() ? FVector::ZeroVector : (SpinAxis * AngSpeedDeg);

	if (!HeadBoneName.IsNone() && Mesh->IsSimulatingPhysics(HeadBoneName))
	{
		Mesh->SetPhysicsLinearVelocity(ClampedVel, true, HeadBoneName);
		if (!AngVelDeg.IsNearlyZero())
		{
			Mesh->SetPhysicsAngularVelocityInDegrees(AngVelDeg, true, HeadBoneName);
		}
	}

	static const FName Spine05Name(TEXT("spine_05"));
	if (Mesh->IsSimulatingPhysics(Spine05Name))
	{
		Mesh->SetPhysicsLinearVelocity(ClampedVel * 0.55f, true, Spine05Name);
	}
}

void UScrubbyPlayerPhysicsComponent::InitializeUpperBodyPhysics()
{
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = OwnerChar ? OwnerChar->GetMesh() : nullptr;
	if (!IsValid(OwnerChar) || !IsValid(Mesh))
	{
		return;
	}

	bHasInitializedPhysics = true;
	PrevActorLocation = OwnerChar->GetActorLocation();
	PrevActorYaw = OwnerChar->GetActorRotation().Yaw;
	bPrevIsCrouched = OwnerChar->bIsCrouched;

	CachedGrabSyncComp = OwnerChar->FindComponentByClass<UScrubbyGrabSyncComponent>();
	CachedPhysicalAnimComp = OwnerChar->FindComponentByClass<UPhysicalAnimationComponent>();
	if (UPhysicalAnimationComponent* PhysAnim = CachedPhysicalAnimComp.Get())
	{
		PhysAnim->SetSkeletalMeshComponent(Mesh);
	}

	// Enforce lightweight head mass on Server, Owning Client, and all Simulated Proxies
	// so the PhysicsAsset's default heavy head never crushes the spine sideways.
	if (!HeadBoneName.IsNone())
	{
		Mesh->SetMassOverrideInKg(HeadBoneName, HeadMassKg, true);
	}

	// Keep physical limbs/head isolated from props, walls, and pawns so only the Capsule collides cleanly.
	if (bIsolateMeshPhysicsCollision)
	{
		Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
}

void UScrubbyPlayerPhysicsComponent::UpdateHeadLook(ACharacter* OwnerChar, USkeletalMeshComponent* Mesh, float DeltaTime, float YawRateDegPerSec)
{
	float TargetPitch = FRotator::NormalizeAxis(OwnerChar->GetBaseAimRotation().Pitch);
	if (!OwnerChar->IsLocallyControlled() && !OwnerChar->HasAuthority())
	{
		// Fallback to GrabSyncComponent's smooth aim pitch if RemoteViewPitch is not yet populated.
		if (const UScrubbyGrabSyncComponent* GrabSync = CachedGrabSyncComp.Get())
		{
			if (FMath::IsNearlyZero(TargetPitch))
			{
				TargetPitch = GrabSync->GetSmoothedRemoteAimPitch();
			}
		}
	}

	TargetPitch = FMath::Clamp(TargetPitch, -MaxHeadPitchDegrees, MaxHeadPitchDegrees);
	const float TargetYawLag = FMath::Clamp(-YawRateDegPerSec * HeadYawLagScale, -MaxHeadYawLagDegrees, MaxHeadYawLagDegrees);

	SmoothedHeadAimPitch = FMath::FInterpTo(SmoothedHeadAimPitch, TargetPitch, DeltaTime, HeadLookInterpSpeed);
	SmoothedHeadTurnYaw = FMath::FInterpTo(SmoothedHeadTurnYaw, TargetYawLag, DeltaTime, HeadLookInterpSpeed);

	// Express the desired Actor-space look delta in Mesh Component Space so Transform (Modify) Bone
	// works regardless of mesh relative rotation (e.g., Yaw -90 on MainCha).
	const FQuat MeshRelQuat = Mesh->GetRelativeRotation().Quaternion();
	const FQuat ActorDeltaQuat = FRotator(SmoothedHeadAimPitch, SmoothedHeadTurnYaw, 0.0f).Quaternion();
	const FQuat CompSpaceDeltaQuat = MeshRelQuat.Inverse() * ActorDeltaQuat * MeshRelQuat;
	SmoothedHeadLookRotation = CompSpaceDeltaQuat.Rotator();
}

void UScrubbyPlayerPhysicsComponent::UpdateDynamicUpperBodyPhysics(ACharacter* OwnerChar, USkeletalMeshComponent* Mesh, float DeltaTime, float YawRateDegPerSec)
{
	// Detect crouch transitions and remote network snaps so pelvis drops/teleports do not launch upper-body bones.
	if (OwnerChar->bIsCrouched != bPrevIsCrouched)
	{
		SpikeDampRemaining = FMath::Max(SpikeDampRemaining, CrouchDampDuration);
	}

	if (!OwnerChar->IsLocallyControlled() && !OwnerChar->HasAuthority())
	{
		const float ActualStepDist = FVector::Dist(PrevActorLocation, OwnerChar->GetActorLocation());
		const float ExpectedMaxDist = OwnerChar->GetVelocity().Size() * FMath::Max(DeltaTime, 0.0f) + ProxySnapDistanceThreshold;
		if (ActualStepDist > ExpectedMaxDist)
		{
			SpikeDampRemaining = FMath::Max(SpikeDampRemaining, 0.08f);
		}
	}

	const float Speed2D = OwnerChar->GetVelocity().Size2D();
	const UCharacterMovementComponent* MoveComp = OwnerChar->GetCharacterMovement();
	const bool bIsFalling = MoveComp && MoveComp->IsFalling();
	const bool bIsFastTurning = FMath::Abs(YawRateDegPerSec) >= FastTurnRateThreshold;

	if (BonkFlopRemaining > 0.0f)
	{
		BonkFlopRemaining = FMath::Max(0.0f, BonkFlopRemaining - DeltaTime);
		CurrentFlopAlpha = 1.0f;
		SpikeDampRemaining = 0.0f;
	}
	else
	{
		const bool bShouldFlop = (Speed2D >= IdleSpeedThreshold) || bIsFalling || bIsFastTurning;
		const float TargetFlop = bShouldFlop ? 1.0f : 0.0f;
		const float InterpSpeed = bShouldFlop ? ReleaseToFlopSpeed : RecoverToUprightSpeed;
		CurrentFlopAlpha = FMath::FInterpTo(CurrentFlopAlpha, TargetFlop, DeltaTime, InterpSpeed);
	}

	float EffectiveWeight = FMath::Lerp(IdleUpperBodyPhysicsWeight, MovingUpperBodyPhysicsWeight, CurrentFlopAlpha);
	const bool bIsSpikeDamping = (SpikeDampRemaining > 0.0f && BonkFlopRemaining <= 0.0f);
	if (bIsSpikeDamping)
	{
		EffectiveWeight *= 0.5f;
		ApplySpikeDamping(Mesh);
		SpikeDampRemaining = FMath::Max(0.0f, SpikeDampRemaining - DeltaTime);
	}

	CurrentUpperBodyPhysicsWeight = FMath::Clamp(EffectiveWeight, 0.0f, 1.0f);

	UPhysicalAnimationComponent* PhysAnim = CachedPhysicalAnimComp.Get();
	if (!PhysAnim)
	{
		PhysAnim = OwnerChar->FindComponentByClass<UPhysicalAnimationComponent>();
		CachedPhysicalAnimComp = PhysAnim;
		if (PhysAnim)
		{
			PhysAnim->SetSkeletalMeshComponent(Mesh);
		}
	}

	UScrubbyGrabSyncComponent* GrabSync = CachedGrabSyncComp.Get();
	if (bManageFreeArmPhysics && !GrabSync)
	{
		GrabSync = OwnerChar->FindComponentByClass<UScrubbyGrabSyncComponent>();
		CachedGrabSyncComp = GrabSync;
	}

	const bool bLeftHandActive = GrabSync && GrabSync->IsHandActive(EScrubbyHandSide::Left);
	const bool bRightHandActive = GrabSync && GrabSync->IsHandActive(EScrubbyHandSide::Right);

	float ArmWeight = FMath::Lerp(IdleArmPhysicsWeight, MovingArmPhysicsWeight, CurrentFlopAlpha);
	if (bIsSpikeDamping)
	{
		ArmWeight *= 0.5f;
	}
	ArmWeight = FMath::Clamp(ArmWeight, 0.0f, 1.0f);

	const int32 SimBodyCount = CountSimulatingBones(Mesh);
	const bool bSimCountChanged = (SimBodyCount != LastSimulatingBodyCount);

	const bool bUpperBodyDirty = bSimCountChanged
		|| (LastAppliedFlopAlpha < 0.0f)
		|| !FMath::IsNearlyEqual(CurrentFlopAlpha, LastAppliedFlopAlpha, 0.005f)
		|| !FMath::IsNearlyEqual(CurrentUpperBodyPhysicsWeight, LastAppliedUpperBodyWeight, 0.005f);

	const bool bArmsDirty = bUpperBodyDirty
		|| !FMath::IsNearlyEqual(ArmWeight, LastAppliedArmWeight, 0.005f)
		|| (bLeftHandActive != bLastAppliedLeftHandActive)
		|| (bRightHandActive != bLastAppliedRightHandActive);

	if (!bUpperBodyDirty && (!bManageFreeArmPhysics || !bArmsDirty))
	{
		return;
	}

	TSet<FName> ProcessedUpperBones;
	TSet<FName> ProcessedArmBones;

	auto ApplyBonePhysics = [&](const FName& BoneName, const FPhysicalAnimationData& Data, float BlendWeight)
	{
		if (BoneName.IsNone())
		{
			return;
		}

		if (PhysAnim)
		{
			PhysAnim->ApplyPhysicalAnimationSettings(BoneName, Data);
		}

		if (Mesh->IsSimulatingPhysics(BoneName))
		{
			if (FBodyInstance* Body = Mesh->GetBodyInstance(BoneName))
			{
				Body->PhysicsBlendWeight = BlendWeight;
			}
		}
	};

	const FName EffectiveSpineRoot = !SpineRootBoneName.IsNone() ? SpineRootBoneName : FName(TEXT("spine_01"));
	const int32 NumBones = Mesh->GetNumBones();

	if (bUpperBodyDirty)
	{
		FPhysicalAnimationData SpineData;
		SpineData.bIsLocalSimulation = true;
		SpineData.OrientationStrength = FMath::Lerp(IdleSpineOrientationStrength, MovingSpineOrientationStrength, CurrentFlopAlpha);
		SpineData.AngularVelocityStrength = FMath::Lerp(IdleSpineAngularVelocityStrength, MovingSpineAngularVelocityStrength, CurrentFlopAlpha);
		SpineData.PositionStrength = 0.0f;
		SpineData.VelocityStrength = 0.0f;
		SpineData.MaxLinearForce = 0.0f;
		SpineData.MaxAngularForce = 0.0f;

		FPhysicalAnimationData HeadData;
		HeadData.bIsLocalSimulation = true;
		HeadData.OrientationStrength = FMath::Lerp(IdleHeadOrientationStrength, MovingHeadOrientationStrength, CurrentFlopAlpha);
		HeadData.AngularVelocityStrength = FMath::Lerp(IdleHeadAngularVelocityStrength, MovingHeadAngularVelocityStrength, CurrentFlopAlpha);
		HeadData.PositionStrength = 0.0f;
		HeadData.VelocityStrength = 0.0f;
		HeadData.MaxLinearForce = 0.0f;
		HeadData.MaxAngularForce = 0.0f;

		// Drive ALL simulating non-arm bones below SpineRootBoneName (covers extra spine/neck/hat bones on MainCha__2_).
		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
		{
			const FName BoneName = Mesh->GetBoneName(BoneIdx);
			if (BoneName.IsNone() || !Mesh->IsSimulatingPhysics(BoneName))
			{
				continue;
			}

			bool bUnusedIsLeft = false;
			if (IsBoneInArmChain(Mesh, BoneName, bUnusedIsLeft))
			{
				continue;
			}

			if (BoneName == EffectiveSpineRoot || Mesh->BoneIsChildOf(BoneName, EffectiveSpineRoot) || UpperBodyDynamicBones.Contains(BoneName))
			{
				ProcessedUpperBones.Add(BoneName);
				const FPhysicalAnimationData& DataToApply = (BoneName == HeadBoneName) ? HeadData : SpineData;
				ApplyBonePhysics(BoneName, DataToApply, CurrentUpperBodyPhysicsWeight);
			}
		}

		for (const FName& BoneName : UpperBodyDynamicBones)
		{
			if (!BoneName.IsNone() && !ProcessedUpperBones.Contains(BoneName))
			{
				ProcessedUpperBones.Add(BoneName);
				const FPhysicalAnimationData& DataToApply = (BoneName == HeadBoneName) ? HeadData : SpineData;
				ApplyBonePhysics(BoneName, DataToApply, CurrentUpperBodyPhysicsWeight);
			}
		}

		LastSimulatingBodyCount = SimBodyCount;
		LastAppliedFlopAlpha = CurrentFlopAlpha;
		LastAppliedUpperBodyWeight = CurrentUpperBodyPhysicsWeight;
	}

	if (bManageFreeArmPhysics && bArmsDirty)
	{
		FPhysicalAnimationData ArmData;
		ArmData.bIsLocalSimulation = true;
		ArmData.OrientationStrength = FMath::Lerp(IdleArmOrientationStrength, MovingArmOrientationStrength, CurrentFlopAlpha);
		ArmData.AngularVelocityStrength = FMath::Lerp(IdleArmAngularVelocityStrength, MovingArmAngularVelocityStrength, CurrentFlopAlpha);
		ArmData.PositionStrength = 0.0f;
		ArmData.VelocityStrength = 0.0f;
		ArmData.MaxLinearForce = 0.0f;
		ArmData.MaxAngularForce = 0.0f;

		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
		{
			const FName BoneName = Mesh->GetBoneName(BoneIdx);
			if (BoneName.IsNone() || !Mesh->IsSimulatingPhysics(BoneName))
			{
				continue;
			}

			bool bIsLeft = false;
			if (IsBoneInArmChain(Mesh, BoneName, bIsLeft))
			{
				if ((bIsLeft && !bLeftHandActive) || (!bIsLeft && !bRightHandActive))
				{
					ProcessedArmBones.Add(BoneName);
					ApplyBonePhysics(BoneName, ArmData, ArmWeight);
				}
			}
		}

		if (!bLeftHandActive)
		{
			for (const FName& BoneName : LeftArmDynamicBones)
			{
				if (!BoneName.IsNone() && !ProcessedArmBones.Contains(BoneName))
				{
					ProcessedArmBones.Add(BoneName);
					ApplyBonePhysics(BoneName, ArmData, ArmWeight);
				}
			}
		}

		if (!bRightHandActive)
		{
			for (const FName& BoneName : RightArmDynamicBones)
			{
				if (!BoneName.IsNone() && !ProcessedArmBones.Contains(BoneName))
				{
					ProcessedArmBones.Add(BoneName);
					ApplyBonePhysics(BoneName, ArmData, ArmWeight);
				}
			}
		}

		LastSimulatingBodyCount = SimBodyCount;
		LastAppliedArmWeight = ArmWeight;
		bLastAppliedLeftHandActive = bLeftHandActive;
		bLastAppliedRightHandActive = bRightHandActive;
	}
}

bool UScrubbyPlayerPhysicsComponent::IsBoneInArmChain(const USkeletalMeshComponent* Mesh, const FName& BoneName, bool& OutIsLeftArm) const
{
	if (!Mesh || BoneName.IsNone())
	{
		return false;
	}

	if (LeftArmDynamicBones.Contains(BoneName))
	{
		OutIsLeftArm = true;
		return true;
	}
	for (const FName& ArmRoot : LeftArmDynamicBones)
	{
		if (!ArmRoot.IsNone() && Mesh->BoneIsChildOf(BoneName, ArmRoot))
		{
			OutIsLeftArm = true;
			return true;
		}
	}

	if (RightArmDynamicBones.Contains(BoneName))
	{
		OutIsLeftArm = false;
		return true;
	}
	for (const FName& ArmRoot : RightArmDynamicBones)
	{
		if (!ArmRoot.IsNone() && Mesh->BoneIsChildOf(BoneName, ArmRoot))
		{
			OutIsLeftArm = false;
			return true;
		}
	}

	return false;
}

int32 UScrubbyPlayerPhysicsComponent::CountSimulatingBones(const USkeletalMeshComponent* Mesh) const
{
	if (!Mesh)
	{
		return 0;
	}

	int32 Count = 0;
	const int32 NumBones = Mesh->GetNumBones();
	for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
	{
		const FName BoneName = Mesh->GetBoneName(BoneIdx);
		if (!BoneName.IsNone() && Mesh->IsSimulatingPhysics(BoneName))
		{
			++Count;
		}
	}
	return Count;
}

void UScrubbyPlayerPhysicsComponent::ApplySpikeDamping(USkeletalMeshComponent* Mesh) const
{
	auto DampBone = [&](const FName& BoneName)
	{
		if (BoneName.IsNone() || !Mesh->IsSimulatingPhysics(BoneName))
		{
			return;
		}

		const FVector LinVel = Mesh->GetPhysicsLinearVelocity(BoneName);
		if (LinVel.SizeSquared() > FMath::Square(DampedMaxLinearSpeed))
		{
			Mesh->SetPhysicsLinearVelocity(LinVel.GetSafeNormal() * DampedMaxLinearSpeed, false, BoneName);
		}

		const FVector AngVelDeg = Mesh->GetPhysicsAngularVelocityInDegrees(BoneName);
		if (AngVelDeg.SizeSquared() > FMath::Square(DampedMaxAngularSpeedDeg))
		{
			Mesh->SetPhysicsAngularVelocityInDegrees(AngVelDeg.GetSafeNormal() * DampedMaxAngularSpeedDeg, false, BoneName);
		}
	};

	TSet<FName> DampedBones;
	const FName EffectiveSpineRoot = !SpineRootBoneName.IsNone() ? SpineRootBoneName : FName(TEXT("spine_01"));
	const int32 NumBones = Mesh->GetNumBones();
	for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
	{
		const FName BoneName = Mesh->GetBoneName(BoneIdx);
		if (!BoneName.IsNone() && (BoneName == EffectiveSpineRoot || Mesh->BoneIsChildOf(BoneName, EffectiveSpineRoot)))
		{
			DampedBones.Add(BoneName);
			DampBone(BoneName);
		}
	}

	for (const FName& BoneName : DampableUpperBodyBones)
	{
		if (!DampedBones.Contains(BoneName))
		{
			DampBone(BoneName);
		}
	}
}
