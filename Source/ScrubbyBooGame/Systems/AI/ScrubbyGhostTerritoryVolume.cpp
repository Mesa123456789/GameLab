// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/AI/ScrubbyGhostTerritoryVolume.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"

AScrubbyGhostTerritoryVolume::AScrubbyGhostTerritoryVolume()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	TerritoryBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TerritoryBox"));
	SetRootComponent(TerritoryBox);

	TerritoryBox->InitBoxExtent(FVector(400.0f, 400.0f, 200.0f));
	TerritoryBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TerritoryBox->SetCanEverAffectNavigation(false);
	TerritoryBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TerritoryBox->SetGenerateOverlapEvents(false);
	TerritoryBox->SetHiddenInGame(true);
	TerritoryBox->ShapeColor = FColor(160, 80, 255);
	TerritoryBox->SetLineThickness(2.5f);
}

bool AScrubbyGhostTerritoryVolume::IsPointInsideTerritory(const FVector& WorldPoint, float ExtraMargin) const
{
	if (!TerritoryBox)
	{
		return true;
	}

	const FTransform& BoxTransform = TerritoryBox->GetComponentTransform();
	const FVector LocalPoint = BoxTransform.InverseTransformPosition(WorldPoint);
	const FVector Extent = TerritoryBox->GetUnscaledBoxExtent();
	const FVector AbsScale = BoxTransform.GetScale3D().GetAbs();

	const float MarginX = (AbsScale.X > KINDA_SMALL_NUMBER) ? (ExtraMargin / AbsScale.X) : 0.0f;
	const float MarginY = (AbsScale.Y > KINDA_SMALL_NUMBER) ? (ExtraMargin / AbsScale.Y) : 0.0f;
	const float MarginZ = (AbsScale.Z > KINDA_SMALL_NUMBER) ? (ExtraMargin / AbsScale.Z) : 0.0f;

	return FMath::Abs(LocalPoint.X) <= (Extent.X + MarginX)
		&& FMath::Abs(LocalPoint.Y) <= (Extent.Y + MarginY)
		&& (!bCheckVerticalBounds || FMath::Abs(LocalPoint.Z) <= (Extent.Z + MarginZ));
}

FVector AScrubbyGhostTerritoryVolume::ClampPointToTerritory(const FVector& WorldPoint, float OverrideInset) const
{
	if (!TerritoryBox)
	{
		return WorldPoint;
	}

	const float EffectiveInset = (OverrideInset >= 0.0f) ? OverrideInset : BoundaryEdgeInset;
	const FTransform& BoxTransform = TerritoryBox->GetComponentTransform();
	const FVector LocalPoint = BoxTransform.InverseTransformPosition(WorldPoint);
	const FVector Extent = TerritoryBox->GetUnscaledBoxExtent();
	const FVector AbsScale = BoxTransform.GetScale3D().GetAbs();

	const float InsetX = (AbsScale.X > KINDA_SMALL_NUMBER) ? (EffectiveInset / AbsScale.X) : 0.0f;
	const float InsetY = (AbsScale.Y > KINDA_SMALL_NUMBER) ? (EffectiveInset / AbsScale.Y) : 0.0f;

	const float MaxX = FMath::Max(0.0f, Extent.X - InsetX);
	const float MaxY = FMath::Max(0.0f, Extent.Y - InsetY);
	const float MaxZ = FMath::Max(0.0f, Extent.Z);

	const FVector ClampedLocal(
		FMath::Clamp(LocalPoint.X, -MaxX, MaxX),
		FMath::Clamp(LocalPoint.Y, -MaxY, MaxY),
		bCheckVerticalBounds ? FMath::Clamp(LocalPoint.Z, -MaxZ, MaxZ) : LocalPoint.Z);

	const FVector ClampedWorld = BoxTransform.TransformPosition(ClampedLocal);

	if (UWorld* World = GetWorld())
	{
		if (const UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
		{
			FNavLocation Projected;
			if (NavSys->ProjectPointToNavigation(ClampedWorld, Projected, FVector(60.0f, 60.0f, 500.0f)))
			{
				return Projected.Location;
			}
		}
	}

	return ClampedWorld;
}

bool AScrubbyGhostTerritoryVolume::GetRandomReachablePointInTerritory(FVector& OutLocation, int32 MaxAttempts) const
{
	if (!TerritoryBox)
	{
		return false;
	}

	UWorld* World = GetWorld();
	const UNavigationSystemV1* NavSys = World ? UNavigationSystemV1::GetCurrent(World) : nullptr;
	if (!NavSys)
	{
		return false;
	}

	const FTransform& BoxTransform = TerritoryBox->GetComponentTransform();
	const FVector Extent = TerritoryBox->GetUnscaledBoxExtent();
	const FVector AbsScale = BoxTransform.GetScale3D().GetAbs();

	const float InsetX = (AbsScale.X > KINDA_SMALL_NUMBER) ? (BoundaryEdgeInset / AbsScale.X) : 0.0f;
	const float InsetY = (AbsScale.Y > KINDA_SMALL_NUMBER) ? (BoundaryEdgeInset / AbsScale.Y) : 0.0f;

	const float MaxX = FMath::Max(0.0f, Extent.X - InsetX);
	const float MaxY = FMath::Max(0.0f, Extent.Y - InsetY);

	const int32 Attempts = FMath::Max(1, MaxAttempts);
	for (int32 i = 0; i < Attempts; ++i)
	{
		const FVector RandomLocal(
			FMath::FRandRange(-MaxX, MaxX),
			FMath::FRandRange(-MaxY, MaxY),
			0.0f);
		const FVector CandidateWorld = BoxTransform.TransformPosition(RandomLocal);

		FNavLocation Projected;
		if (NavSys->ProjectPointToNavigation(CandidateWorld, Projected, FVector(60.0f, 60.0f, 300.0f)))
		{
			OutLocation = Projected.Location;
			return true;
		}
	}

	FNavLocation CenterProjected;
	if (NavSys->ProjectPointToNavigation(BoxTransform.GetLocation(), CenterProjected, FVector(120.0f, 120.0f, 350.0f)))
	{
		OutLocation = CenterProjected.Location;
		return true;
	}

	return false;
}
