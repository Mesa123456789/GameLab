// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyRoomPrefabBase.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Systems/MapGen/ScrubbyMapGenAlgorithm.h"
#include "Systems/MapGen/ScrubbyMapThemeDataAsset.h"
#include "UObject/ConstructorHelpers.h"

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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		FallbackUnitCubeMesh = CubeFinder.Object;
	}

	auto CreatePreviewISM = [this](const TCHAR* CompName) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* ISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(CompName);
		ISM->SetupAttachment(RoomRoot);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetHiddenInGame(true);
		ISM->bIsEditorOnly = true;
		if (FallbackUnitCubeMesh)
		{
			ISM->SetStaticMesh(FallbackUnitCubeMesh);
		}
		return ISM;
	};

	PreviewFloorISM = CreatePreviewISM(TEXT("PreviewFloorISM"));
	PreviewWallISM = CreatePreviewISM(TEXT("PreviewWallISM"));
	PreviewCeilingISM = CreatePreviewISM(TEXT("PreviewCeilingISM"));
}

void AScrubbyRoomPrefabBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshEditorGuides();
}

FScrubbyMapRoomDefinition AScrubbyRoomPrefabBase::BuildRoomDefinition() const
{
	FScrubbyMapRoomDefinition Def;
	Def.RoomId = !RoomId.IsNone() ? RoomId : GetClass()->GetFName();
	Def.RoomCode = RoomCode;
	Def.DisplayName = !DisplayName.IsEmpty() ? DisplayName : FText::FromName(Def.RoomId);
	Def.RoleTags = RoleTags;
	Def.SizeCells = FIntPoint(FMath::Max(1, SizeCells.X), FMath::Max(1, SizeCells.Y));
	Def.bIsFixedRoom = false;
	Def.ElevationCm = ElevationCm;
	Def.bIsStartRoom = bIsStartRoom;
	Def.bIsHubRoom = bIsHubRoom;
	Def.bIsPuppetSpawnRoom = bIsPuppetSpawnRoom;
	Def.bAllow90DegreeRotation = bAllow90DegreeRotation;
	Def.OptionalPoolWeight = FMath::Max(0.01f, OptionalPoolWeight);
	Def.DoorSlots = DoorSlots;
	Def.RoomPrefabClass = TSoftClassPtr<AActor>(GetClass());
	Def.FloorMaterialOverride = FloorMaterialOverride;
	Def.WallMaterialOverride = WallMaterialOverride;
	Def.CeilingMaterialOverride = CeilingMaterialOverride;
	Def.bSkipGreyboxShell = bSkipGreyboxShell;
	return Def;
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
	if (PreviewFloorISM)
	{
		PreviewFloorISM->ClearInstances();
	}
	if (PreviewWallISM)
	{
		PreviewWallISM->ClearInstances();
	}
	if (PreviewCeilingISM)
	{
		PreviewCeilingISM->ClearInstances();
	}

	for (UBoxComponent* Guide : DoorClearanceGuides)
	{
		if (IsValid(Guide))
		{
			Guide->DestroyComponent();
		}
	}
	DoorClearanceGuides.Reset();

	// Only render 3D preview shell & wireframes inside the Blueprint Editor Viewport (never in Level Editor Preview or Game/PIE)
	if (!GetWorld() || GetWorld()->WorldType != EWorldType::EditorPreview)
	{
		if (RoomBoundsGuide)
		{
			RoomBoundsGuide->SetVisibility(false, false);
		}
		return;
	}

#if WITH_EDITOR
	const UScrubbyMapThemeDataAsset* Theme = PreviewTheme.IsNull() ? nullptr : Cast<UScrubbyMapThemeDataAsset>(PreviewTheme.LoadSynchronous());

	const float CellSize = Theme ? Theme->CellSizeCm : FMath::Max(100.0f, PreviewCellSizeCm);
	const float CeilingH = Theme ? Theme->WallHeightCm : FMath::Max(200.0f, PreviewCeilingHeightCm);
	const float WallT = Theme ? Theme->WallThicknessCm : FMath::Max(10.0f, PreviewWallThicknessCm);
	const float FloorT = Theme ? Theme->FloorThicknessCm : 24.0f;
	const float CeilingT = Theme ? Theme->CeilingThicknessCm : 24.0f;
	const float DoorW = FMath::Clamp(Theme ? Theme->DoorOpeningWidthCm : 140.0f, 60.0f, CellSize - 10.0f);
	const float DoorH = FMath::Clamp(Theme ? Theme->DoorOpeningHeightCm : 240.0f, 160.0f, CeilingH - 10.0f);

	const int32 CellsX = FMath::Max(1, SizeCells.X);
	const int32 CellsY = FMath::Max(1, SizeCells.Y);

	const FVector Extent(
		static_cast<double>(CellsY) * CellSize * 0.5,
		static_cast<double>(CellsX) * CellSize * 0.5,
		CeilingH * 0.5);

	if (RoomBoundsGuide)
	{
		RoomBoundsGuide->SetVisibility(bShowGuideWireframes, false);
		RoomBoundsGuide->SetBoxExtent(Extent, false);
		RoomBoundsGuide->SetRelativeLocation(FVector(0.0, 0.0, Extent.Z));
	}

	auto AddPreviewBox = [](UInstancedStaticMeshComponent* TargetISM, const FVector& Center, const FVector& BoxSize, const FRotator& Rot = FRotator(0.0f, 0.0f, 0.0f))
	{
		if (!TargetISM || BoxSize.X <= 0.1 || BoxSize.Y <= 0.1 || BoxSize.Z <= 0.1)
		{
			return;
		}
		TargetISM->AddInstance(FTransform(Rot, Center, BoxSize / 100.0), false);
	};

	auto LoadDefaultTheatreMat = [](const TCHAR* AssetPath) -> UMaterialInterface*
	{
		return Cast<UMaterialInterface>(FSoftObjectPath(AssetPath).TryLoad());
	};

	// Resolve preview materials (Room Override -> PreviewTheme -> Built-in Theater Materials)
	UMaterialInterface* FloorMat = FloorMaterialOverride.IsNull() ? nullptr : Cast<UMaterialInterface>(FloorMaterialOverride.LoadSynchronous());
	if (!FloorMat && Theme)
	{
		FloorMat = (ElevationCm > 1.0f && !Theme->StageFloorMaterial.IsNull())
			? Cast<UMaterialInterface>(Theme->StageFloorMaterial.LoadSynchronous())
			: Cast<UMaterialInterface>(Theme->FloorMaterial.LoadSynchronous());
	}
	if (!FloorMat)
	{
		FloorMat = LoadDefaultTheatreMat(ElevationCm > 1.0f
			? TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_85420e.MI_Theater_85420e")
			: TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_383430.MI_Theater_383430"));
	}

	UMaterialInterface* WallMat = WallMaterialOverride.IsNull() ? nullptr : Cast<UMaterialInterface>(WallMaterialOverride.LoadSynchronous());
	if (!WallMat && Theme)
	{
		WallMat = Cast<UMaterialInterface>(Theme->WallMaterial.LoadSynchronous());
	}
	if (!WallMat)
	{
		WallMat = LoadDefaultTheatreMat(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_5c574f.MI_Theater_5c574f"));
	}

	UMaterialInterface* CeilingMat = CeilingMaterialOverride.IsNull() ? nullptr : Cast<UMaterialInterface>(CeilingMaterialOverride.LoadSynchronous());
	if (!CeilingMat && Theme)
	{
		CeilingMat = Cast<UMaterialInterface>(Theme->CeilingMaterial.LoadSynchronous());
	}
	if (!CeilingMat)
	{
		CeilingMat = LoadDefaultTheatreMat(TEXT("/Game/ScrubbyBoo/Theater/Materials/MI_Theater_09090b.MI_Theater_09090b"));
	}

	if (PreviewFloorISM && FloorMat) { PreviewFloorISM->SetMaterial(0, FloorMat); }
	if (PreviewWallISM && WallMat) { PreviewWallISM->SetMaterial(0, WallMat); }
	if (PreviewCeilingISM && CeilingMat) { PreviewCeilingISM->SetMaterial(0, CeilingMat); }

	// Map DoorSlots onto exact perimeter cell indices per side
	enum class ECellOpening : uint8 { Solid, Doorway, OpenPassage };
	TMap<TPair<EScrubbyCardinalDir, int32>, ECellOpening> SlotMap;

	for (const FScrubbyDoorSlotSpec& Slot : DoorSlots)
	{
		const int32 SideLen = (Slot.Side == EScrubbyCardinalDir::North || Slot.Side == EScrubbyCardinalDir::South) ? CellsX : CellsY;
		if (SideLen <= 0)
		{
			continue;
		}

		if (Slot.bAllowAnyCellOnSide)
		{
			if (Slot.bIsInternalPassage)
			{
				for (int32 i = 0; i < SideLen; ++i)
				{
					SlotMap.Add(TPair<EScrubbyCardinalDir, int32>(Slot.Side, i), ECellOpening::OpenPassage);
				}
			}
			else
			{
				const int32 CenterOff = SideLen / 2;
				SlotMap.FindOrAdd(TPair<EScrubbyCardinalDir, int32>(Slot.Side, CenterOff)) = ECellOpening::Doorway;
			}
		}
		else
		{
			const int32 Off = (Slot.OffsetAlongSide >= 0) ? FMath::Clamp(Slot.OffsetAlongSide, 0, SideLen - 1) : (SideLen / 2);
			SlotMap.Add(
				TPair<EScrubbyCardinalDir, int32>(Slot.Side, Off),
				Slot.bIsInternalPassage ? ECellOpening::OpenPassage : ECellOpening::Doorway);
		}
	}

	// 1. Realtime 3D Floor, Ceiling, Perimeter Walls & Lumen-Tight Corner Pillars
	if (bShowPreviewRoomShell)
	{
		const double TotalX = static_cast<double>(CellsY) * CellSize;
		const double TotalY = static_cast<double>(CellsX) * CellSize;

		AddPreviewBox(PreviewFloorISM, FVector(0.0, 0.0, -FloorT * 0.5), FVector(TotalX, TotalY, FloorT));

		if (bShowPreviewCeiling)
		{
			AddPreviewBox(PreviewCeilingISM, FVector(0.0, 0.0, CeilingH + CeilingT * 0.5), FVector(TotalX, TotalY, CeilingT));
		}

		static const EScrubbyCardinalDir Dirs[4] = {
			EScrubbyCardinalDir::North,
			EScrubbyCardinalDir::East,
			EScrubbyCardinalDir::South,
			EScrubbyCardinalDir::West
		};

		for (EScrubbyCardinalDir Dir : Dirs)
		{
			const int32 SideLen = (Dir == EScrubbyCardinalDir::North || Dir == EScrubbyCardinalDir::South) ? CellsX : CellsY;
			const FRotator EdgeRot(0.0f, FScrubbyMapGenAlgorithm::DirToYawDegrees(Dir), 0.0f);

			for (int32 Off = 0; Off < SideLen; ++Off)
			{
				const ECellOpening* FoundOpening = SlotMap.Find(TPair<EScrubbyCardinalDir, int32>(Dir, Off));
				const ECellOpening Opening = FoundOpening ? *FoundOpening : ECellOpening::Solid;
				if (Opening == ECellOpening::OpenPassage)
				{
					continue;
				}

				FVector EdgeMid = FVector::ZeroVector;
				if (Dir == EScrubbyCardinalDir::North || Dir == EScrubbyCardinalDir::South)
				{
					const double CellCenterY = (static_cast<double>(Off) + 0.5 - static_cast<double>(CellsX) * 0.5) * CellSize;
					const double WallX = (Dir == EScrubbyCardinalDir::North) ? Extent.X : -Extent.X;
					EdgeMid = FVector(WallX, CellCenterY, 0.0);
				}
				else
				{
					const double CellCenterX = (static_cast<double>(Off) + 0.5 - static_cast<double>(CellsY) * 0.5) * CellSize;
					const double WallY = (Dir == EScrubbyCardinalDir::East) ? Extent.Y : -Extent.Y;
					EdgeMid = FVector(CellCenterX, WallY, 0.0);
				}

				if (Opening == ECellOpening::Doorway)
				{
					const float JambW = (CellSize - DoorW) * 0.5f;
					const float JambOffsetY = (DoorW + JambW) * 0.5f;
					AddPreviewBox(PreviewWallISM, EdgeMid + EdgeRot.RotateVector(FVector(0.0, -JambOffsetY, DoorH * 0.5f)), FVector(WallT, JambW, DoorH), EdgeRot);
					AddPreviewBox(PreviewWallISM, EdgeMid + EdgeRot.RotateVector(FVector(0.0, JambOffsetY, DoorH * 0.5f)), FVector(WallT, JambW, DoorH), EdgeRot);
					const float HeaderH = CeilingH - DoorH;
					if (HeaderH > 1.0f)
					{
						AddPreviewBox(PreviewWallISM, EdgeMid + FVector(0.0, 0.0, DoorH + HeaderH * 0.5f), FVector(WallT, CellSize, HeaderH), EdgeRot);
					}
				}
				else
				{
					AddPreviewBox(PreviewWallISM, EdgeMid + FVector(0.0, 0.0, CeilingH * 0.5f), FVector(WallT, CellSize, CeilingH), EdgeRot);
				}
			}
		}

		// 4 Lumen-tight corner pillars
		const float PillarH = CeilingH + FloorT + CeilingT;
		const float PillarCenterZ = (CeilingH + CeilingT - FloorT) * 0.5f;
		for (double SX : { -1.0, 1.0 })
		{
			for (double SY : { -1.0, 1.0 })
			{
				AddPreviewBox(PreviewWallISM, FVector(SX * Extent.X, SY * Extent.Y, PillarCenterZ), FVector(WallT, WallT, PillarH));
			}
		}
	}

	// 2. Green Doorway Clearance Guides aligned to exact DoorSlots offsets
	if (bShowGuideWireframes)
	{
		const double HalfX = Extent.X;
		const double HalfY = Extent.Y;
		const double ClearanceDepth = CellSize * 0.45;

		for (const FScrubbyDoorSlotSpec& Slot : DoorSlots)
		{
			const int32 SideLen = (Slot.Side == EScrubbyCardinalDir::North || Slot.Side == EScrubbyCardinalDir::South) ? CellsX : CellsY;
			if (SideLen <= 0)
			{
				continue;
			}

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
			ClearanceBox->ShapeColor = Slot.bIsMainEntrance ? FColor(255, 80, 80) : FColor(60, 230, 110);
			ClearanceBox->SetLineThickness(2.5f);

			const double SpanHalfWidth = Slot.bAllowAnyCellOnSide
				? (static_cast<double>(SideLen) * CellSize * 0.5 - 15.0)
				: (DoorW * 0.5);

			const int32 Off = (Slot.OffsetAlongSide >= 0) ? FMath::Clamp(Slot.OffsetAlongSide, 0, SideLen - 1) : (SideLen / 2);
			const double AlongCenter = Slot.bAllowAnyCellOnSide
				? 0.0
				: ((static_cast<double>(Off) + 0.5 - static_cast<double>(SideLen) * 0.5) * CellSize);

			FVector BoxExtent(ClearanceDepth, SpanHalfWidth, 120.0);
			FVector RelLoc(0.0, 0.0, 120.0);

			switch (Slot.Side)
			{
			case EScrubbyCardinalDir::North:
				RelLoc.X = HalfX - ClearanceDepth;
				RelLoc.Y = AlongCenter;
				break;
			case EScrubbyCardinalDir::South:
				RelLoc.X = -HalfX + ClearanceDepth;
				RelLoc.Y = AlongCenter;
				break;
			case EScrubbyCardinalDir::East:
				BoxExtent = FVector(SpanHalfWidth, ClearanceDepth, 120.0);
				RelLoc.X = AlongCenter;
				RelLoc.Y = HalfY - ClearanceDepth;
				break;
			case EScrubbyCardinalDir::West:
			default:
				BoxExtent = FVector(SpanHalfWidth, ClearanceDepth, 120.0);
				RelLoc.X = AlongCenter;
				RelLoc.Y = -HalfY + ClearanceDepth;
				break;
			}

			ClearanceBox->SetBoxExtent(BoxExtent, false);
			ClearanceBox->SetRelativeLocation(RelLoc);
			ClearanceBox->RegisterComponent();
			DoorClearanceGuides.Add(ClearanceBox);
		}
	}
#endif
}
