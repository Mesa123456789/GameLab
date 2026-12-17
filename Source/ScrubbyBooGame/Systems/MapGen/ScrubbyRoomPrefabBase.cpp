// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"

#include "Components/BoxComponent.h"
#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"

AScrubbyRoomPrefabBase::AScrubbyRoomPrefabBase()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = false;

	RoomRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RoomRoot"));
	SetRootComponent(RoomRoot);

	RoomBoundsGuide = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomBoundsGuide"));
	RoomBoundsGuide->SetupAttachment(RoomRoot);
	RoomBoundsGuide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RoomBoundsGuide->SetGenerateOverlapEvents(false);
	RoomBoundsGuide->SetCanEverAffectNavigation(false);
	RoomBoundsGuide->SetHiddenInGame(true);
	RoomBoundsGuide->ShapeColor = FColor(70, 180, 255);
	RoomBoundsGuide->SetLineThickness(2.0f);
}

void AScrubbyRoomPrefabBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshEditorGuides();
}

void AScrubbyRoomPrefabBase::OnMapRoomInitialized_Implementation(
	const FScrubbyPlacedRoom& RoomData,
	const TArray<FScrubbyDoorwayPlacement>& RoomDoorways,
	int32 MapSeed)
{
	BP_OnRoomInitialized(RoomData, RoomDoorways, MapSeed);
}

void AScrubbyRoomPrefabBase::RefreshEditorGuides()
{
#if WITH_EDITOR
	const FVector Extent(
		static_cast<double>(FMath::Max(1, PreviewSizeCells.Y)) * PreviewCellSizeCm * 0.5,
		static_cast<double>(FMath::Max(1, PreviewSizeCells.X)) * PreviewCellSizeCm * 0.5,
		PreviewCeilingHeightCm * 0.5);

	if (RoomBoundsGuide)
	{
		RoomBoundsGuide->SetBoxExtent(Extent, false);
		RoomBoundsGuide->SetRelativeLocation(FVector(0.0, 0.0, Extent.Z));
	}

	for (UBoxComponent* Guide : DoorClearanceGuides)
	{
		if (IsValid(Guide))
		{
			Guide->DestroyComponent();
		}
	}
	DoorClearanceGuides.Reset();

	// Only create visual doorway clearance boxes in editor/blueprint preview worlds
	if (!GetWorld() || GetWorld()->IsGameWorld())
	{
		return;
	}

	const double HalfX = Extent.X;
	const double HalfY = Extent.Y;
	const double ClearanceDepth = PreviewCellSizeCm * 0.45;

	for (int32 i = 0; i < PreviewDoorSides.Num(); ++i)
	{
		const EScrubbyCardinalDir Side = PreviewDoorSides[i];
		UBoxComponent* ClearanceBox = NewObject<UBoxComponent>(this);
		if (!ClearanceBox)
		{
			continue;
		}

		ClearanceBox->SetupAttachment(RoomRoot);
		ClearanceBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ClearanceBox->SetGenerateOverlapEvents(false);
		ClearanceBox->SetCanEverAffectNavigation(false);
		ClearanceBox->SetHiddenInGame(true);
		ClearanceBox->ShapeColor = FColor(60, 230, 110);
		ClearanceBox->SetLineThickness(2.5f);

		FVector BoxExtent(ClearanceDepth, 75.0, 120.0);
		FVector RelLoc(0.0, 0.0, 120.0);

		switch (Side)
		{
		case EScrubbyCardinalDir::North:
			RelLoc.X = HalfX - ClearanceDepth;
			break;
		case EScrubbyCardinalDir::South:
			RelLoc.X = -HalfX + ClearanceDepth;
			break;
		case EScrubbyCardinalDir::East:
			BoxExtent = FVector(75.0, ClearanceDepth, 120.0);
			RelLoc.Y = HalfY - ClearanceDepth;
			break;
		case EScrubbyCardinalDir::West:
		default:
			BoxExtent = FVector(75.0, ClearanceDepth, 120.0);
			RelLoc.Y = -HalfY + ClearanceDepth;
			break;
		}

		ClearanceBox->SetBoxExtent(BoxExtent, false);
		ClearanceBox->SetRelativeLocation(RelLoc);
		ClearanceBox->RegisterComponent();
		DoorClearanceGuides.Add(ClearanceBox);
	}
#endif
}
