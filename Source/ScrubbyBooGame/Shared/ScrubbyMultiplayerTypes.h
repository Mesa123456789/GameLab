// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "ScrubbyMultiplayerTypes.generated.h"

class AActor;
class APawn;
class UPrimitiveComponent;

/** Identifies which player hand is performing a grab or IK reach action. */
UENUM(BlueprintType)
enum class EScrubbyHandSide : uint8
{
	Left  UMETA(DisplayName = "Left Hand"),
	Right UMETA(DisplayName = "Right Hand")
};

/** Describes how a held object or tool is physically presented and synchronized. */
UENUM(BlueprintType)
enum class EScrubbyHoldMode : uint8
{
	None              UMETA(DisplayName = "None"),
	GenericCameraHold UMETA(DisplayName = "Generic Camera Hold"),
	ToolGrip          UMETA(DisplayName = "Tool Grip"),
	PhysicsDrag       UMETA(DisplayName = "Physics Handle Drag")
};

/** Categories of cleanable targets tracked across the level. */
UENUM(BlueprintType)
enum class EScrubbyDirtType : uint8
{
	Stain   UMETA(DisplayName = "Stain"),
	Cobweb  UMETA(DisplayName = "Cobweb"),
	Garbage UMETA(DisplayName = "Garbage")
};

/** High-level category of actor struck by a swung held tool or item. */
UENUM(BlueprintType)
enum class EScrubbyImpactTargetKind : uint8
{
	Prop  UMETA(DisplayName = "Physics Prop"),
	Ally  UMETA(DisplayName = "Ally Player"),
	Enemy UMETA(DisplayName = "Enemy / Ghost"),
	World UMETA(DisplayName = "World")
};

/** Server-validated payload describing a swung held-item impact for gameplay reactions and cosmetic VFX/SFX. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbySwingImpactInfo
{
	GENERATED_BODY()

	/** The held tool or item that was swung. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	TObjectPtr<AActor> SwungActor = nullptr;

	/** The player pawn swinging the held actor. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	TObjectPtr<APawn> InstigatorPawn = nullptr;

	/** The target actor struck by the swing. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	TObjectPtr<AActor> HitActor = nullptr;

	/** World-space impact location. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	FVector ImpactLocation = FVector::ZeroVector;

	/** World-space swing velocity vector at impact (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	FVector SwingVelocity = FVector::ZeroVector;

	/** Scalar swing speed at impact (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	float SwingSpeed = 0.0f;

	/** Accumulated directional relative arc distance (cm) swept before impact (distinguishes real swings from mouse jitter). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	float SwingArcDistance = 0.0f;

	/** Categorized target type struck by the swing. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Impact")
	EScrubbyImpactTargetKind TargetKind = EScrubbyImpactTargetKind::Prop;
};

/** Replicated per-hand grab state synchronized from Server to Owning Client and Simulated Proxies. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyHandSyncState
{
	GENERATED_BODY()

	/** True while the player is actively extending this hand to grab or reach. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bIsReaching = false;

	/** Active hold mode for this hand (None when empty). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	EScrubbyHoldMode HoldMode = EScrubbyHoldMode::None;

	/** Replicated actor currently held or dragged by this hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	TObjectPtr<AActor> HeldActor = nullptr;

	/** Optional component on HeldActor targeted by the grab or physics handle. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	TObjectPtr<UPrimitiveComponent> HeldComponent = nullptr;

	/** Optional skeletal bone name grabbed by a physics handle. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FName GrabBoneName = NAME_None;

	/** Returns true when this hand is currently holding or dragging an actor. */
	bool IsHolding() const
	{
		return HeldActor != nullptr && HoldMode != EScrubbyHoldMode::None;
	}

	bool operator==(const FScrubbyHandSyncState& Other) const
	{
		return bIsReaching == Other.bIsReaching
			&& HoldMode == Other.HoldMode
			&& HeldActor == Other.HeldActor
			&& HeldComponent == Other.HeldComponent
			&& GrabBoneName == Other.GrabBoneName;
	}

	bool operator!=(const FScrubbyHandSyncState& Other) const
	{
		return !(*this == Other);
	}
};

/** Quantized world-space IK targets replicated to other players (COND_SkipOwner) for smooth third-person arms. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyRemoteAimState
{
	GENERATED_BODY()

	/** Quantized world-space target for the left hand IK. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FVector_NetQuantize10 LeftHandTarget = FVector::ZeroVector;

	/** Quantized world-space target for the right hand IK. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FVector_NetQuantize10 RightHandTarget = FVector::ZeroVector;

	/** World-space target rotation for the left hand or held item presentation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FRotator LeftHandRotation = FRotator::ZeroRotator;

	/** World-space target rotation for the right hand or held item presentation. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FRotator RightHandRotation = FRotator::ZeroRotator;

	/** Local camera/control aim pitch in degrees for remote spine/arm pitch alignment. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	float AimPitch = 0.0f;

	/** True if LeftHandTarget contains a valid active reach/hold target. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bHasLeftTarget = false;

	/** True if RightHandTarget contains a valid active reach/hold target. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bHasRightTarget = false;

	/** Quantized world-space location of the actor currently held by the left hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FVector_NetQuantize10 LeftHeldActorLocation = FVector::ZeroVector;

	/** World-space rotation of the actor currently held by the left hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FRotator LeftHeldActorRotation = FRotator::ZeroRotator;

	/** True when LeftHeldActorLocation/Rotation carries an active held-actor transform. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bHasLeftHeldActorTransform = false;

	/** Quantized world-space location of the actor currently held by the right hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FVector_NetQuantize10 RightHeldActorLocation = FVector::ZeroVector;

	/** World-space rotation of the actor currently held by the right hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	FRotator RightHeldActorRotation = FRotator::ZeroRotator;

	/** True when RightHeldActorLocation/Rotation carries an active held-actor transform. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Grab")
	bool bHasRightHeldActorTransform = false;
};

/** Server-authoritative cleaning task counters replicated for HUD and win-condition checks. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyCleaningProgress
{
	GENERATED_BODY()

	/** Total Stain cleanables registered in the level. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 StainTotal = 0;

	/** Uncleaned Stain count remaining. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 StainRemaining = 0;

	/** Total Cobweb cleanables registered in the level. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 CobwebTotal = 0;

	/** Uncleaned Cobweb count remaining. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 CobwebRemaining = 0;

	/** Total Garbage cleanables registered in the level. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 GarbageTotal = 0;

	/** Uncollected Garbage count remaining. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 GarbageRemaining = 0;

	/** True when at least one task exists and all mandatory categories have reached zero remaining. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	bool bAllCompleted = false;

	/** Sum of TaskWeight across all registered cleanables. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	float TotalWeight = 0.0f;

	/** Sum of completed weighted progress across all registered cleanables. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	float CompletedWeight = 0.0f;

	/** Weighted completion percentage in [0.0, 100.0] (never rounded to 100.0 unless bAllCompleted is true). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	float WeightedCompletedPercent = 0.0f;

	/** Total mandatory cleanables registered in the level. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 MandatoryTotal = 0;

	/** Uncleaned mandatory cleanables remaining. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	int32 MandatoryRemaining = 0;

	/** Fraction [0.0, 1.0] of the round's allowed re-dirty budget consumed so far. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Cleaning")
	float RedirtyBudgetUsedRatio = 0.0f;
};
