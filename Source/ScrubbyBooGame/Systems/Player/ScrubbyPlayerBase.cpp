// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Player/ScrubbyPlayerBase.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "ScrubbyBooGame.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyPuppetBehaviorComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerPhysicsComponent.h"
#include "Systems/Revival/ScrubbyRevivalComponent.h"

AScrubbyPlayerBase::AScrubbyPlayerBase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(66.0f);
	SetMinNetUpdateFrequency(10.0f);

	GrabSyncComponent = CreateDefaultSubobject<UScrubbyGrabSyncComponent>(TEXT("GrabSyncComponent"));
	PlayerPhysicsComponent = CreateDefaultSubobject<UScrubbyPlayerPhysicsComponent>(TEXT("PlayerPhysicsComponent"));
	DurabilityComponent = CreateDefaultSubobject<UScrubbyDurabilityComponent>(TEXT("DurabilityComponent"));
	RevivalComponent = CreateDefaultSubobject<UScrubbyRevivalComponent>(TEXT("RevivalComponent"));

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bEnablePhysicsInteraction = false;
	}
}

void AScrubbyPlayerBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyPlayerBase, bIsRagdolled);
	DOREPLIFETIME(AScrubbyPlayerBase, ReplicatedRagdollImpulse);
	DOREPLIFETIME(AScrubbyPlayerBase, bReplicatedRagdollSlipFeetFirst);
}

void AScrubbyPlayerBase::BeginPlay()
{
	if (GrabSyncComponent)
	{
		GrabSyncComponent->OnLocalPlayerReady.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleLocalPlayerReady);
		GrabSyncComponent->OnHandStateChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleHandStateChanged);
		GrabSyncComponent->OnScrubbingChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleScrubbingChanged);
		GrabSyncComponent->OnGrabRejected.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleGrabRejected);
		GrabSyncComponent->OnHeldItemImpact.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleHeldItemImpact);
	}

	if (DurabilityComponent)
	{
		DurabilityComponent->OnDurabilityChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleDurabilityChanged);
		DurabilityComponent->OnSoulDetachedChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleSoulDetachedChanged);
	}

	if (RevivalComponent)
	{
		RevivalComponent->OnSpiritFormChanged.AddUniqueDynamic(this, &AScrubbyPlayerBase::HandleSpiritFormChanged);
	}

	Super::BeginPlay();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bEnablePhysicsInteraction = false;
	}

	CacheDefaultMeshAndCapsuleSettings();

	if (bIsRagdolled)
	{
		ApplyRagdollState(true);
	}
	UpdateRagdollTickEnabled();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
		if (GrabSyncComponent->IsLocalSetupReady() && !bHasFiredLocalPlayerReady)
		{
			TryDispatchLocalPlayerReady(Cast<APlayerController>(GetController()));
		}
	}
}

void AScrubbyPlayerBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float SafeDeltaTime = FMath::Min(DeltaTime, 0.05f);

	if (bIsRagdolled)
	{
		if (HasAuthority())
		{
			UpdateRagdollServer(SafeDeltaTime);
		}
		else
		{
			UpdateRagdollClientSync(SafeDeltaTime);
		}
	}
	else if (bIsRecoveringFromRagdoll)
	{
		UpdateRagdollRecovery(SafeDeltaTime);
	}
}

void AScrubbyPlayerBase::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if ((!bIsRagdolled && !bIsRecoveringFromRagdoll) || !IsLocallyControlled() || !IsValid(MeshComp))
	{
		Super::CalcCamera(DeltaTime, OutResult);
		return;
	}

	if (bIsRecoveringFromRagdoll && !bIsRagdolled)
	{
		const float Alpha = (RagdollGetUpDuration > KINDA_SMALL_NUMBER)
			? FMath::Clamp(RagdollRecoveryElapsed / RagdollGetUpDuration, 0.0f, 1.0f)
			: 1.0f;
		const float EaseAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.2f);

		FVector TargetFPLoc = GetActorLocation() + FVector(0.0f, 0.0f, BaseEyeHeight);
		float TargetFOV = 90.0f;
		if (const UCameraComponent* FPCamera = FindComponentByClass<UCameraComponent>())
		{
			TargetFPLoc = FPCamera->GetComponentLocation();
			TargetFOV = FPCamera->FieldOfView;
		}
		const FRotator TargetFPRot = Controller ? Controller->GetControlRotation() : GetActorRotation();

		OutResult.Location = FMath::Lerp(RecoveryStartCameraLoc, TargetFPLoc, EaseAlpha);
		OutResult.Rotation = FQuat::Slerp(RecoveryStartCameraRot.Quaternion(), TargetFPRot.Quaternion(), EaseAlpha).Rotator();
		OutResult.FOV = TargetFOV;
		return;
	}

	const FVector PelvisLoc = (!RagdollPelvisBoneName.IsNone() && MeshComp->DoesSocketExist(RagdollPelvisBoneName))
		? MeshComp->GetSocketLocation(RagdollPelvisBoneName)
		: MeshComp->GetComponentLocation();
	if (PelvisLoc.ContainsNaN())
	{
		Super::CalcCamera(DeltaTime, OutResult);
		return;
	}

	const FVector FocusLoc = PelvisLoc + FVector(0.0f, 0.0f, RagdollCameraHeightOffset);
	const FRotator ViewRot = Controller ? Controller->GetControlRotation() : GetActorRotation();

	FVector DesiredCamLoc = FocusLoc - (ViewRot.Vector() * RagdollCameraDistance);
	if (UWorld* World = GetWorld())
	{
		FCollisionObjectQueryParams ObjParams;
		ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyRagdollCamera), false);
		QueryParams.AddIgnoredActor(this);

		FHitResult CamHit;
		if (World->SweepSingleByObjectType(
			CamHit,
			FocusLoc,
			DesiredCamLoc,
			FQuat::Identity,
			ObjParams,
			FCollisionShape::MakeSphere(12.0f),
			QueryParams))
		{
			DesiredCamLoc = CamHit.Location + (CamHit.ImpactNormal * 6.0f);
		}
	}

	if (!bHasInitializedRagdollCam)
	{
		SmoothedRagdollCameraLoc = FocusLoc - (ViewRot.Vector() * 40.0f);
		bHasInitializedRagdollCam = true;
	}
	SmoothedRagdollCameraLoc = FMath::VInterpTo(SmoothedRagdollCameraLoc, DesiredCamLoc, DeltaTime, RagdollCameraInterpSpeed);

	const FVector CamDir = FocusLoc - SmoothedRagdollCameraLoc;
	OutResult.Location = SmoothedRagdollCameraLoc;
	OutResult.Rotation = CamDir.IsNearlyZero() ? ViewRot : CamDir.Rotation();
	LastRagdollCameraRot = OutResult.Rotation;
	if (const UCameraComponent* FPCamera = FindComponentByClass<UCameraComponent>())
	{
		OutResult.FOV = FPCamera->FieldOfView;
	}
	else
	{
		OutResult.FOV = 90.0f;
	}
}

void AScrubbyPlayerBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::UnPossessed()
{
	if (HasAuthority() && bDropAllOnUnpossess && GrabSyncComponent)
	{
		GrabSyncComponent->ForceDropAll();
	}

	Super::UnPossessed();
}

void AScrubbyPlayerBase::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::OnRep_Controller()
{
	Super::OnRep_Controller();

	if (GrabSyncComponent)
	{
		GrabSyncComponent->NotifyControllerChanged();
	}
}

void AScrubbyPlayerBase::TryDispatchLocalPlayerReady(APlayerController* LocalController)
{
	if (bHasFiredLocalPlayerReady || !HasActorBegunPlay() || !IsValid(LocalController) || !IsLocallyControlled())
	{
		return;
	}

	bHasFiredLocalPlayerReady = true;
	BP_OnLocalPlayerReady(LocalController);
}

void AScrubbyPlayerBase::HandleLocalPlayerReady(APlayerController* LocalController)
{
	TryDispatchLocalPlayerReady(LocalController);
}

void AScrubbyPlayerBase::HandleHandStateChanged(EScrubbyHandSide Hand, const FScrubbyHandSyncState& NewState)
{
	BP_OnHandStateChanged(Hand, NewState);
}

void AScrubbyPlayerBase::HandleScrubbingChanged(bool bNewScrubbing)
{
	BP_OnScrubbingChanged(bNewScrubbing);
}

void AScrubbyPlayerBase::HandleGrabRejected(EScrubbyHandSide Hand, AActor* TargetActor, const FString& Reason)
{
	BP_OnGrabRejected(Hand, TargetActor, Reason);
}

void AScrubbyPlayerBase::HandleHeldItemImpact(const FScrubbySwingImpactInfo& ImpactInfo)
{
	BP_OnHeldItemImpact(ImpactInfo);
}

void AScrubbyPlayerBase::HandleDurabilityChanged(int32 NewDurability, int32 MaxDurability, int32 Delta)
{
	BP_OnDurabilityChanged(NewDurability, MaxDurability, Delta);
}

void AScrubbyPlayerBase::HandleSoulDetachedChanged(bool bNewSoulDetached)
{
	BP_OnSoulDetachedChanged(bNewSoulDetached);
}

void AScrubbyPlayerBase::HandleSpiritFormChanged(bool bInSpiritForm)
{
	BP_OnSpiritFormChanged(bInSpiritForm);
}

void AScrubbyPlayerBase::SubmitPuppetSkillCheckInput()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	if (HasAuthority())
	{
		Server_SubmitPuppetSkillCheckInput_Implementation();
	}
	else
	{
		Server_SubmitPuppetSkillCheckInput();
	}
}

void AScrubbyPlayerBase::Server_SubmitPuppetSkillCheckInput_Implementation()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return;
	}

	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		if (const AScrubbyGhostCharacter* Ghost = *It)
		{
			if (UScrubbyPuppetBehaviorComponent* Puppet = Ghost->FindComponentByClass<UScrubbyPuppetBehaviorComponent>())
			{
				if (Puppet->ServerSubmitSkillCheckInput(this))
				{
					return;
				}
			}
		}
	}
}

bool AScrubbyPlayerBase::IsRagdollImmune() const
{
	if (PostRecoveryRagdollImmunityDuration <= 0.0f || RagdollImmunityEndTime < 0.0)
	{
		return false;
	}

	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < RagdollImmunityEndTime;
}

bool AScrubbyPlayerBase::OnServerToolSwingImpact_Implementation(const FScrubbySwingImpactInfo& ImpactInfo)
{
	if (!HasAuthority() || ImpactInfo.InstigatorPawn == this || bIsRagdolled || bIsRecoveringFromRagdoll)
	{
		return false;
	}

	FVector KnockbackDir = ImpactInfo.SwingVelocity;
	KnockbackDir.Z = 0.0f;
	if (KnockbackDir.IsNearlyZero() && IsValid(ImpactInfo.InstigatorPawn))
	{
		KnockbackDir = GetActorLocation() - ImpactInfo.InstigatorPawn->GetActorLocation();
		KnockbackDir.Z = 0.0f;
	}

	if (KnockbackDir.IsNearlyZero())
	{
		KnockbackDir = -GetActorForwardVector();
		KnockbackDir.Z = 0.0f;
	}
	KnockbackDir.Normalize();

	if (bAllowRagdollOnBigBonk
		&& !IsRagdollImmune()
		&& ImpactInfo.SwingSpeed >= BigBonkRagdollMinSwingSpeed
		&& ImpactInfo.SwingArcDistance >= BigBonkRagdollMinArcDistance)
	{
		const float LaunchHoriz = FMath::Clamp(ImpactInfo.SwingSpeed * 0.72f, 450.0f, RagdollMaxImpulseSpeed);
		const FVector RagdollLaunch = (KnockbackDir * LaunchHoriz) + FVector(0.0f, 0.0f, RagdollUpwardImpulseSpeed);
		if (ServerEnterRagdoll(RagdollLaunch, DefaultRagdollDuration))
		{
			Multicast_PlayToolBonkFeedback(ImpactInfo.ImpactLocation, KnockbackDir, ImpactInfo.SwingSpeed);
			return true;
		}
	}

	const float Alpha = FMath::Clamp(ImpactInfo.SwingSpeed / FMath::Max(AllyBonkReferenceMaxSwingSpeed, 1.0f), 0.0f, 1.0f);
	const float KnockbackHoriz = FMath::Lerp(AllyBonkMinKnockbackSpeed, AllyBonkMaxKnockbackSpeed, Alpha);
	const FVector LaunchVel = (KnockbackDir * KnockbackHoriz) + FVector(0.0f, 0.0f, AllyBonkUpwardHopSpeed);

	LaunchCharacter(LaunchVel, false, false);
	Multicast_PlayToolBonkFeedback(ImpactInfo.ImpactLocation, KnockbackDir, ImpactInfo.SwingSpeed);
	return true;
}

bool AScrubbyPlayerBase::ServerEnterRagdoll(FVector LaunchImpulse, float Duration)
{
	if (!HasAuthority() || bIsRagdolled || bIsRecoveringFromRagdoll || IsRagdollImmune())
	{
		return false;
	}

	if (LaunchImpulse.SizeSquared() > FMath::Square(RagdollMaxImpulseSpeed))
	{
		LaunchImpulse = LaunchImpulse.GetSafeNormal() * RagdollMaxImpulseSpeed;
	}

	ReplicatedRagdollImpulse = FVector_NetQuantize10(LaunchImpulse);
	bReplicatedRagdollSlipFeetFirst = false;
	ActiveRagdollDuration = (Duration > 0.0f) ? Duration : DefaultRagdollDuration;
	RagdollStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	bIsRagdolled = true;
	OnRep_IsRagdolled();

	if (AScrubbyMissionPlayerState* MissionPS = GetPlayerState<AScrubbyMissionPlayerState>())
	{
		MissionPS->ServerRecordFall();
	}

	return true;
}

bool AScrubbyPlayerBase::ServerEnterSlipRagdoll(FVector SlipDirection, float SlideSpeed, float Duration)
{
	if (!HasAuthority() || bIsRagdolled || bIsRecoveringFromRagdoll || IsRagdollImmune())
	{
		return false;
	}

	FVector HorizontalDir(SlipDirection.X, SlipDirection.Y, 0.0f);
	if (!HorizontalDir.Normalize())
	{
		HorizontalDir = GetActorForwardVector();
		HorizontalDir.Z = 0.0f;
		HorizontalDir.Normalize();
	}

	const float ClampedSlideSpeed = FMath::Clamp(SlideSpeed, 150.0f, RagdollMaxImpulseSpeed);
	ReplicatedRagdollImpulse = FVector_NetQuantize10(HorizontalDir * ClampedSlideSpeed);
	bReplicatedRagdollSlipFeetFirst = true;
	ActiveRagdollDuration = (Duration > 0.0f) ? Duration : DefaultRagdollDuration;
	RagdollStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	bIsRagdolled = true;
	OnRep_IsRagdolled();

	if (AScrubbyMissionPlayerState* MissionPS = GetPlayerState<AScrubbyMissionPlayerState>())
	{
		MissionPS->ServerRecordFall();
	}

	return true;
}

void AScrubbyPlayerBase::ServerExitRagdoll()
{
	if (!HasAuthority() || !bIsRagdolled)
	{
		return;
	}

	UWorld* World = GetWorld();
	USkeletalMeshComponent* MeshComp = GetMesh();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 88.0f;

	FVector BaseLoc = GetActorLocation();
	if (IsValid(MeshComp))
	{
		BaseLoc = (!RagdollPelvisBoneName.IsNone() && MeshComp->DoesSocketExist(RagdollPelvisBoneName))
			? MeshComp->GetSocketLocation(RagdollPelvisBoneName)
			: MeshComp->GetComponentLocation();
	}

	FVector StandLoc(BaseLoc.X, BaseLoc.Y, BaseLoc.Z + HalfHeight * 0.5f);
	if (World)
	{
		FCollisionObjectQueryParams ObjParams;
		ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyRagdollStandFloor), false);
		QueryParams.AddIgnoredActor(this);

		FHitResult FloorHit;
		const FVector TraceStart(BaseLoc.X, BaseLoc.Y, BaseLoc.Z + 80.0f);
		const FVector TraceEnd(BaseLoc.X, BaseLoc.Y, BaseLoc.Z - 160.0f);
		if (World->LineTraceSingleByObjectType(FloorHit, TraceStart, TraceEnd, ObjParams, QueryParams)
			&& FloorHit.ImpactNormal.Z > 0.5f)
		{
			StandLoc.Z = FloorHit.ImpactPoint.Z + HalfHeight + 2.0f;
		}
	}

	if (World)
	{
		World->FindTeleportSpot(this, StandLoc, GetActorRotation());
	}
	SetActorLocation(StandLoc, false, nullptr, ETeleportType::TeleportPhysics);

	bIsRagdolled = false;
	OnRep_IsRagdolled();
}

void AScrubbyPlayerBase::ServerApplySoftBrushJiggle(FVector BrushDirection, float StrengthScale)
{
	if (!HasAuthority() || bIsRagdolled || bIsRecoveringFromRagdoll || SoftBrushJiggleSpeed <= 0.0f || BrushDirection.ContainsNaN())
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (LastSoftBrushJiggleTime >= 0.0 && (Now - LastSoftBrushJiggleTime) < static_cast<double>(SoftBrushJiggleCooldown))
	{
		return;
	}

	BrushDirection.Z = 0.0f;
	if (!BrushDirection.Normalize())
	{
		return;
	}

	const float JiggleSpeed = FMath::Clamp(SoftBrushJiggleSpeed * StrengthScale, 25.0f, 110.0f);
	LastSoftBrushJiggleTime = Now;
	Multicast_PlaySoftBrushJiggle(FVector_NetQuantize10(BrushDirection), JiggleSpeed);
}

void AScrubbyPlayerBase::Multicast_PlaySoftBrushJiggle_Implementation(FVector_NetQuantize10 BrushDirection, float JiggleSpeed)
{
	if (!bIsRagdolled && PlayerPhysicsComponent)
	{
		PlayerPhysicsComponent->ApplyUpperBodyBonkImpulse(FVector(BrushDirection) * JiggleSpeed, 0.22f);
	}
}

void AScrubbyPlayerBase::OnRep_IsRagdolled()
{
	if (bAppliedRagdollVisualState == bIsRagdolled)
	{
		return;
	}

	ApplyRagdollState(bIsRagdolled);
	UpdateRagdollTickEnabled();
	OnRagdollStateChanged.Broadcast(bIsRagdolled);
	BP_OnRagdollStateChanged(bIsRagdolled);
}

void AScrubbyPlayerBase::CacheDefaultMeshAndCapsuleSettings()
{
	if (bCachedDefaultTransforms)
	{
		return;
	}

	if (const USkeletalMeshComponent* MeshComp = GetMesh())
	{
		CachedMeshRelativeTransform = MeshComp->GetRelativeTransform();
		CachedMeshCollisionEnabled = MeshComp->GetCollisionEnabled();
		CachedMeshCollisionObjectType = MeshComp->GetCollisionObjectType();
		bSavedOwnerNoSeeBeforeRagdoll = MeshComp->bOwnerNoSee;
		bSavedPauseAnimsBeforeRagdoll = MeshComp->bPauseAnims;
	}

	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		CachedCapsuleCollisionEnabled = Capsule->GetCollisionEnabled();
	}

	bCachedDefaultTransforms = true;
}

void AScrubbyPlayerBase::ApplyRagdollState(bool bEnableRagdoll)
{
	CacheDefaultMeshAndCapsuleSettings();
	bAppliedRagdollVisualState = bEnableRagdoll;

	USkeletalMeshComponent* MeshComp = GetMesh();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();

	if (bEnableRagdoll)
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("[Ragdoll] %s entering ragdoll (Auth=%d, Local=%d)"),
			*GetName(), HasAuthority() ? 1 : 0, IsLocallyControlled() ? 1 : 0);

		bIsRecoveringFromRagdoll = false;
		RagdollRecoveryElapsed = 0.0f;

		if (PlayerPhysicsComponent)
		{
			PlayerPhysicsComponent->SetFullRagdollActive(true);
		}

		if (HasAuthority())
		{
			if (bDropItemsOnRagdoll && GrabSyncComponent)
			{
				GrabSyncComponent->ForceDropAll();
			}
		}

		if ((HasAuthority() || IsLocallyControlled()) && MoveComp)
		{
			MoveComp->StopMovementImmediately();
			MoveComp->SetMovementMode(MOVE_None);
		}

		if (Capsule)
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		if (MeshComp)
		{
			bSavedPauseAnimsBeforeRagdoll = MeshComp->bPauseAnims;
			MeshComp->bPauseAnims = true;

			if (IsLocallyControlled())
			{
				bSavedOwnerNoSeeBeforeRagdoll = MeshComp->bOwnerNoSee;
				MeshComp->SetOwnerNoSee(false);
			}

			// Copy world transform directly BEFORE enabling absolute flags so UpdateComponentToWorld never snaps to (0,0,-88).
			MeshComp->SetAllBodiesSimulatePhysics(false);
			const FTransform PreRagdollWorldTM = MeshComp->GetComponentTransform();
			MeshComp->SetRelativeLocation_Direct(PreRagdollWorldTM.GetLocation());
			MeshComp->SetRelativeRotation_Direct(PreRagdollWorldTM.Rotator());
			MeshComp->SetAbsolute(true, true, false);

			MeshComp->SetEnableGravity(true);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			MeshComp->SetCollisionObjectType(ECC_PhysicsBody);
			MeshComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			MeshComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
			MeshComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
			MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

			MeshComp->SetAllBodiesSimulatePhysics(true);
			MeshComp->bBlendPhysics = true;
			MeshComp->SetAllBodiesPhysicsBlendWeight(1.0f);
			MeshComp->WakeAllRigidBodies();

			const FVector Impulse(ReplicatedRagdollImpulse);
			if (!Impulse.ContainsNaN() && !Impulse.IsNearlyZero())
			{
				if (bReplicatedRagdollSlipFeetFirst)
				{
					const FVector SlipDir = FVector(Impulse.X, Impulse.Y, 0.0f).GetSafeNormal();
					const float SlideSpeed = FVector(Impulse.X, Impulse.Y, 0.0f).Size();
					if (!SlipDir.IsNearlyZero())
					{
						MeshComp->SetAllPhysicsLinearVelocity(SlipDir * SlideSpeed, false);

						const float PelvisZ = (!RagdollPelvisBoneName.IsNone() && MeshComp->DoesSocketExist(RagdollPelvisBoneName))
							? MeshComp->GetSocketLocation(RagdollPelvisBoneName).Z
							: (MeshComp->GetComponentLocation().Z + 90.0f);

						const int32 NumBones = MeshComp->GetNumBones();
						for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
						{
							const FName BoneName = MeshComp->GetBoneName(BoneIdx);
							if (!BoneName.IsNone() && MeshComp->IsSimulatingPhysics(BoneName))
							{
								const float BodyZ = MeshComp->GetBoneLocation(BoneName).Z;
								const float HeightNorm = FMath::Clamp((BodyZ - PelvisZ) / 85.0f, -1.0f, 1.0f);
								FVector BodyVel = FVector::ZeroVector;
								if (HeightNorm < 0.0f)
								{
									// Feet/legs shoot forward and slightly upward on slip.
									const float LowerFactor = -HeightNorm;
									BodyVel = (SlipDir * (SlideSpeed * (1.0f + LowerFactor * 0.85f))) + FVector(0.0f, 0.0f, 175.0f * LowerFactor);
								}
								else
								{
									// Torso and head lag slightly behind so the body falls backward while sliding forward.
									BodyVel = (SlipDir * (SlideSpeed * FMath::Lerp(0.95f, 0.25f, HeightNorm))) + FVector(0.0f, 0.0f, 55.0f * (1.0f - HeightNorm));
								}
								MeshComp->SetPhysicsLinearVelocity(BodyVel, false, BoneName);
							}
						}

						if (!RagdollPelvisBoneName.IsNone() && MeshComp->IsSimulatingPhysics(RagdollPelvisBoneName))
						{
							const FVector BackTumbleAxis = FVector::CrossProduct(SlipDir, FVector::UpVector).GetSafeNormal();
							if (!BackTumbleAxis.IsNearlyZero())
							{
								MeshComp->SetPhysicsAngularVelocityInDegrees(BackTumbleAxis * 260.0f, false, RagdollPelvisBoneName);
							}
						}
					}
				}
				else
				{
					if (!RagdollPelvisBoneName.IsNone() && MeshComp->IsSimulatingPhysics(RagdollPelvisBoneName))
					{
						MeshComp->SetPhysicsLinearVelocity(Impulse, false, RagdollPelvisBoneName);
						const FVector TumbleAxis = FVector::CrossProduct(FVector::UpVector, Impulse.GetSafeNormal()).GetSafeNormal();
						if (!TumbleAxis.IsNearlyZero())
						{
							MeshComp->SetPhysicsAngularVelocityInDegrees(TumbleAxis * 220.0f, false, RagdollPelvisBoneName);
						}
					}
					static const FName HeadBone(TEXT("head"));
					if (MeshComp->IsSimulatingPhysics(HeadBone))
					{
						MeshComp->SetPhysicsLinearVelocity(Impulse * 1.15f, false, HeadBone);
					}
				}
			}
		}

		bHasInitializedRagdollCam = false;
	}
	else
	{
		UE_LOG(LogScrubbyBooGame, Log, TEXT("[Ragdoll] %s exiting ragdoll (Auth=%d)"),
			*GetName(), HasAuthority() ? 1 : 0);

		if (RagdollGetUpDuration <= KINDA_SMALL_NUMBER || !IsValid(MeshComp))
		{
			FinishRagdollRecovery();
			return;
		}

		bIsRecoveringFromRagdoll = true;
		RagdollRecoveryElapsed = 0.0f;
		UpdateRagdollTickEnabled();

		const FTransform StandingFallbackTM = Capsule
			? (CachedMeshRelativeTransform * Capsule->GetComponentTransform())
			: (CachedMeshRelativeTransform * GetActorTransform());
		RecoveryStartMeshWorldTM = MeshComp->GetComponentTransform();
		if (RecoveryStartMeshWorldTM.ContainsNaN())
		{
			RecoveryStartMeshWorldTM = StandingFallbackTM;
		}

		RecoveryStartCameraLoc = bHasInitializedRagdollCam
			? SmoothedRagdollCameraLoc
			: (GetActorLocation() + FVector(0.0f, 0.0f, BaseEyeHeight));
		RecoveryStartCameraRot = bHasInitializedRagdollCam
			? LastRagdollCameraRot
			: (Controller ? Controller->GetControlRotation() : GetActorRotation());

		// Keep pelvis kinematic so the mesh smoothly rises from the floor while upper body physics gently un-blends.
		MeshComp->SetEnableGravity(false);
		MeshComp->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
		MeshComp->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		MeshComp->SetCollisionEnabled(CachedMeshCollisionEnabled);
		MeshComp->SetCollisionObjectType(CachedMeshCollisionObjectType);
		MeshComp->bPauseAnims = bSavedPauseAnimsBeforeRagdoll;

		MeshComp->SetAllBodiesSimulatePhysics(false);
		static const FName Spine01Name(TEXT("spine_01"));
		MeshComp->SetAllBodiesBelowSimulatePhysics(Spine01Name, true, true);
		MeshComp->bBlendPhysics = true;
		MeshComp->SetAllBodiesBelowPhysicsBlendWeight(Spine01Name, 1.0f, false, true);

		if (Capsule)
		{
			Capsule->SetCollisionEnabled(CachedCapsuleCollisionEnabled);
		}
	}
}

void AScrubbyPlayerBase::UpdateRagdollRecovery(float DeltaTime)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!IsValid(MeshComp) || RagdollGetUpDuration <= KINDA_SMALL_NUMBER)
	{
		FinishRagdollRecovery();
		return;
	}

	RagdollRecoveryElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(RagdollRecoveryElapsed / RagdollGetUpDuration, 0.0f, 1.0f);
	const float EaseAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.2f);

	const FTransform TargetStandingWorldTM = Capsule
		? (CachedMeshRelativeTransform * Capsule->GetComponentTransform())
		: (CachedMeshRelativeTransform * GetActorTransform());

	const FVector BlendedLoc = FMath::Lerp(RecoveryStartMeshWorldTM.GetLocation(), TargetStandingWorldTM.GetLocation(), EaseAlpha);
	const FQuat BlendedRot = FQuat::Slerp(RecoveryStartMeshWorldTM.GetRotation(), TargetStandingWorldTM.GetRotation(), EaseAlpha);
	MeshComp->SetWorldLocationAndRotation(BlendedLoc, BlendedRot, false, nullptr, ETeleportType::None);

	static const FName Spine01Name(TEXT("spine_01"));
	MeshComp->SetAllBodiesBelowPhysicsBlendWeight(Spine01Name, FMath::Lerp(1.0f, 0.22f, EaseAlpha), false, true);

	if (IsLocallyControlled() && Alpha >= 0.72f)
	{
		MeshComp->SetOwnerNoSee(bSavedOwnerNoSeeBeforeRagdoll);
	}

	if (Alpha >= 1.0f)
	{
		FinishRagdollRecovery();
	}
}

void AScrubbyPlayerBase::FinishRagdollRecovery()
{
	bIsRecoveringFromRagdoll = false;
	RagdollRecoveryElapsed = 0.0f;
	bHasInitializedRagdollCam = false;
	UpdateRagdollTickEnabled();

	USkeletalMeshComponent* MeshComp = GetMesh();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();

	if (IsValid(MeshComp))
	{
		MeshComp->SetEnableGravity(true);
		MeshComp->SetAllBodiesSimulatePhysics(false);
		MeshComp->bBlendPhysics = false;
		MeshComp->PutAllRigidBodiesToSleep();
		MeshComp->SetAllBodiesPhysicsBlendWeight(0.0f);

		MeshComp->SetRelativeLocation_Direct(CachedMeshRelativeTransform.GetLocation());
		MeshComp->SetRelativeRotation_Direct(CachedMeshRelativeTransform.Rotator());
		MeshComp->SetAbsolute(false, false, false);
		MeshComp->SetRelativeTransform(CachedMeshRelativeTransform, false, nullptr, ETeleportType::TeleportPhysics);

		MeshComp->SetCollisionEnabled(CachedMeshCollisionEnabled);
		MeshComp->SetCollisionObjectType(CachedMeshCollisionObjectType);
		MeshComp->bPauseAnims = bSavedPauseAnimsBeforeRagdoll;

		if (IsLocallyControlled())
		{
			MeshComp->SetOwnerNoSee(bSavedOwnerNoSeeBeforeRagdoll);
		}
	}

	if (Capsule)
	{
		Capsule->SetCollisionEnabled(CachedCapsuleCollisionEnabled);
	}

	if ((HasAuthority() || IsLocallyControlled()) && MoveComp)
	{
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	if (PlayerPhysicsComponent)
	{
		PlayerPhysicsComponent->SetFullRagdollActive(false);
	}

	if (PostRecoveryRagdollImmunityDuration > 0.0f)
	{
		if (const UWorld* World = GetWorld())
		{
			RagdollImmunityEndTime = World->GetTimeSeconds() + static_cast<double>(PostRecoveryRagdollImmunityDuration);
		}
	}
}

void AScrubbyPlayerBase::UpdateRagdollTickEnabled()
{
	SetActorTickEnabled(bIsRagdolled || bIsRecoveringFromRagdoll);
}

void AScrubbyPlayerBase::UpdateRagdollServer(float /*DeltaTime*/)
{
	UWorld* World = GetWorld();
	USkeletalMeshComponent* MeshComp = GetMesh();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !IsValid(MeshComp))
	{
		return;
	}

	const FVector PelvisLoc = (!RagdollPelvisBoneName.IsNone() && MeshComp->DoesSocketExist(RagdollPelvisBoneName))
		? MeshComp->GetSocketLocation(RagdollPelvisBoneName)
		: MeshComp->GetComponentLocation();
	if (PelvisLoc.ContainsNaN())
	{
		ServerExitRagdoll();
		return;
	}

	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 88.0f;
	float TargetZ = PelvisLoc.Z + HalfHeight * 0.5f;

	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ScrubbyRagdollTrackFloor), false);
	QueryParams.AddIgnoredActor(this);

	FHitResult FloorHit;
	if (World->LineTraceSingleByObjectType(
		FloorHit,
		FVector(PelvisLoc.X, PelvisLoc.Y, PelvisLoc.Z + 80.0f),
		FVector(PelvisLoc.X, PelvisLoc.Y, PelvisLoc.Z - 140.0f),
		ObjParams,
		QueryParams) && FloorHit.ImpactNormal.Z > 0.5f)
	{
		TargetZ = FloorHit.ImpactPoint.Z + HalfHeight;
	}

	// Keep the hidden capsule (and replicated ActorLocation) synced to the sliding ragdoll pelvis without teleporting Mesh physics.
	SetActorLocation(FVector(PelvisLoc.X, PelvisLoc.Y, TargetZ), false, nullptr, ETeleportType::None);

	const double Elapsed = World->GetTimeSeconds() - RagdollStartTime;
	float PelvisSpeed = 0.0f;
	if (!RagdollPelvisBoneName.IsNone() && MeshComp->IsSimulatingPhysics(RagdollPelvisBoneName))
	{
		const FVector PelvisVel = MeshComp->GetPhysicsLinearVelocity(RagdollPelvisBoneName);
		PelvisSpeed = PelvisVel.Size();
		if (RagdollMaxImpulseSpeed > 0.0f && PelvisSpeed > RagdollMaxImpulseSpeed)
		{
			MeshComp->SetPhysicsLinearVelocity((PelvisVel / PelvisSpeed) * RagdollMaxImpulseSpeed, false, RagdollPelvisBoneName);
			PelvisSpeed = RagdollMaxImpulseSpeed;
		}
	}

	if ((Elapsed >= static_cast<double>(ActiveRagdollDuration) && PelvisSpeed <= RagdollSettleSpeedThreshold)
		|| Elapsed >= static_cast<double>(MaxRagdollDuration))
	{
		ServerExitRagdoll();
	}
}

void AScrubbyPlayerBase::UpdateRagdollClientSync(float /*DeltaTime*/)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!IsValid(MeshComp) || RagdollPelvisBoneName.IsNone() || !MeshComp->IsSimulatingPhysics(RagdollPelvisBoneName))
	{
		return;
	}

	const FVector PelvisLoc = MeshComp->GetSocketLocation(RagdollPelvisBoneName);
	const FVector ServerActorLoc = GetActorLocation();
	FVector DriftXY = ServerActorLoc - PelvisLoc;
	DriftXY.Z = 0.0f;

	const float DriftDist = DriftXY.Size();
	if (DriftDist > 85.0f)
	{
		const FVector PullVel = (DriftXY / DriftDist) * FMath::Min(DriftDist * 2.5f, 220.0f);
		const FVector CurrentVel = MeshComp->GetPhysicsLinearVelocity(RagdollPelvisBoneName);
		MeshComp->SetPhysicsLinearVelocity(FVector(PullVel.X, PullVel.Y, CurrentVel.Z), false, RagdollPelvisBoneName);
	}
}

void AScrubbyPlayerBase::Multicast_PlayToolBonkFeedback_Implementation(FVector_NetQuantize10 ImpactLocation, FVector_NetQuantize10 BonkDirection, float SwingSpeed)
{
	const FVector Dir(BonkDirection);
	if (!bIsRagdolled && PlayerPhysicsComponent)
	{
		const float WhiplashSpeed = FMath::Clamp(SwingSpeed * AllyBonkWhiplashVelocityScale, 140.0f, 340.0f);
		PlayerPhysicsComponent->ApplyUpperBodyBonkImpulse(Dir * WhiplashSpeed);
	}

	BP_OnBonkedByTool(FVector(ImpactLocation), Dir, SwingSpeed);
}
