// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Player/ScrubbyPlayerPhysicsComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"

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
		return;
	}

	const float SafeDeltaTime = FMath::Max(DeltaTime, 1.0e-4f);
	const float YawDelta = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurrentYaw);
	const float YawRateDegPerSec = YawDelta / SafeDeltaTime;

	UpdateHeadLook(OwnerChar, Mesh, DeltaTime, YawRateDegPerSec);

	if (bManageUpperBodyPhysics)
	{
		UpdateDynamicUpperBodyPhysics(OwnerChar, Mesh, DeltaTime, YawRateDegPerSec);
	}

	PrevActorLocation = CurrentLoc;
	PrevActorYaw = CurrentYaw;
	bPrevIsCrouched = OwnerChar->bIsCrouched;
}

void UScrubbyPlayerPhysicsComponent::ReinitializeUpperBodyPhysics()
{
	bHasInitializedPhysics = false;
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

	if (OwnerChar)
	{
		if (USkeletalMeshComponent* Mesh = OwnerChar->GetMesh())
		{
			static const FName Spine01Name(TEXT("spine_01"));
			Mesh->SetAllBodiesBelowSimulatePhysics(Spine01Name, true, false);
			Mesh->SetAllBodiesBelowPhysicsBlendWeight(Spine01Name, IdleUpperBodyPhysicsWeight, false, false);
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

	for (const FName& BoneName : UpperBodyDynamicBones)
	{
		const FPhysicalAnimationData& DataToApply = (BoneName == HeadBoneName) ? HeadData : SpineData;
		ApplyBonePhysics(BoneName, DataToApply, CurrentUpperBodyPhysicsWeight);
	}

	if (bManageFreeArmPhysics)
	{
		UScrubbyGrabSyncComponent* GrabSync = CachedGrabSyncComp.Get();
		if (!GrabSync)
		{
			GrabSync = OwnerChar->FindComponentByClass<UScrubbyGrabSyncComponent>();
			CachedGrabSyncComp = GrabSync;
		}

		float ArmWeight = FMath::Lerp(IdleArmPhysicsWeight, MovingArmPhysicsWeight, CurrentFlopAlpha);
		if (bIsSpikeDamping)
		{
			ArmWeight *= 0.5f;
		}
		ArmWeight = FMath::Clamp(ArmWeight, 0.0f, 1.0f);

		FPhysicalAnimationData ArmData;
		ArmData.bIsLocalSimulation = true;
		ArmData.OrientationStrength = FMath::Lerp(IdleArmOrientationStrength, MovingArmOrientationStrength, CurrentFlopAlpha);
		ArmData.AngularVelocityStrength = FMath::Lerp(IdleArmAngularVelocityStrength, MovingArmAngularVelocityStrength, CurrentFlopAlpha);
		ArmData.PositionStrength = 0.0f;
		ArmData.VelocityStrength = 0.0f;
		ArmData.MaxLinearForce = 0.0f;
		ArmData.MaxAngularForce = 0.0f;

		if (!GrabSync || !GrabSync->IsHandActive(EScrubbyHandSide::Left))
		{
			for (const FName& BoneName : LeftArmDynamicBones)
			{
				ApplyBonePhysics(BoneName, ArmData, ArmWeight);
			}
		}

		if (!GrabSync || !GrabSync->IsHandActive(EScrubbyHandSide::Right))
		{
			for (const FName& BoneName : RightArmDynamicBones)
			{
				ApplyBonePhysics(BoneName, ArmData, ArmWeight);
			}
		}
	}
}

void UScrubbyPlayerPhysicsComponent::ApplySpikeDamping(USkeletalMeshComponent* Mesh) const
{
	for (const FName& BoneName : DampableUpperBodyBones)
	{
		if (BoneName.IsNone() || !Mesh->IsSimulatingPhysics(BoneName))
		{
			continue;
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
	}
}
