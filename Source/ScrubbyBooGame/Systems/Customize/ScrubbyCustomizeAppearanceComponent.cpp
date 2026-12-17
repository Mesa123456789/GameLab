// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Customize/ScrubbyCustomizeAppearanceComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Customize/ScrubbyCustomizeSaveGame.h"
#include "TimerManager.h"

namespace
{
	constexpr int32 MaxCustomizeColorEntries = 16;
	constexpr int32 MaxInitialSyncAttempts = 20;
}

UScrubbyCustomizeAppearanceComponent::UScrubbyCustomizeAppearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UScrubbyCustomizeAppearanceComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyCustomizeAppearanceComponent, ReplicatedPartColors);
}

void UScrubbyCustomizeAppearanceComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ReplicatedPartColors.Num() > 0)
	{
		ApplyReplicatedColorsToMesh();
	}

	if (bAutoLoadAndSyncOnBeginPlay && GetNetMode() != NM_DedicatedServer)
	{
		TrySyncSavedColorsForLocalOwner();
		if (!bHasSyncedLocalSave)
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					InitialSyncTimerHandle,
					this,
					&UScrubbyCustomizeAppearanceComponent::TrySyncSavedColorsForLocalOwner,
					0.25f,
					true);
			}
		}
	}
}

void UScrubbyCustomizeAppearanceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

bool UScrubbyCustomizeAppearanceComponent::IsOwnerLocallyControlled() const
{
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		return OwnerPawn->IsLocallyControlled();
	}
	return false;
}

USkeletalMeshComponent* UScrubbyCustomizeAppearanceComponent::ResolveOwnerCharacterMesh() const
{
	if (const ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
	{
		return OwnerChar->GetMesh();
	}
	if (const AActor* OwnerActor = GetOwner())
	{
		return OwnerActor->FindComponentByClass<USkeletalMeshComponent>();
	}
	return nullptr;
}

FName UScrubbyCustomizeAppearanceComponent::CanonicalizePartSlotName(FName RawSlotName)
{
	if (RawSlotName.IsNone())
	{
		return NAME_None;
	}

	const FString Lower = RawSlotName.ToString().TrimStartAndEnd().ToLower();
	if (Lower == TEXT("body"))
	{
		return FName(TEXT("Body"));
	}
	if (Lower == TEXT("hat"))
	{
		return FName(TEXT("Hat"));
	}
	if (Lower == TEXT("shirt"))
	{
		return FName(TEXT("Shirt"));
	}
	if (Lower == TEXT("collar"))
	{
		return FName(TEXT("Collar"));
	}
	if (Lower == TEXT("apron"))
	{
		return FName(TEXT("Apron"));
	}
	if (Lower == TEXT("pan") || Lower == TEXT("pants") || Lower == TEXT("trousers"))
	{
		return FName(TEXT("Pan"));
	}
	if (Lower == TEXT("shoes") || Lower == TEXT("shoe"))
	{
		return FName(TEXT("Shoes"));
	}

	return FName(*RawSlotName.ToString().TrimStartAndEnd());
}

TArray<FScrubbyPartColorEntry> UScrubbyCustomizeAppearanceComponent::SanitizeColorEntries(const TArray<FScrubbyPartColorEntry>& InEntries)
{
	TArray<FScrubbyPartColorEntry> OutEntries;
	OutEntries.Reserve(FMath::Min(InEntries.Num(), MaxCustomizeColorEntries));
	TMap<FName, int32> SlotToIndex;

	for (const FScrubbyPartColorEntry& RawEntry : InEntries)
	{
		const FName CanonicalSlot = CanonicalizePartSlotName(RawEntry.SlotName);
		if (CanonicalSlot.IsNone())
		{
			continue;
		}

		FLinearColor SafeColor = RawEntry.Color;
		if (!FMath::IsFinite(SafeColor.R) || !FMath::IsFinite(SafeColor.G) || !FMath::IsFinite(SafeColor.B))
		{
			SafeColor = FLinearColor::White;
		}
		SafeColor.R = FMath::Clamp(SafeColor.R, 0.0f, 4.0f);
		SafeColor.G = FMath::Clamp(SafeColor.G, 0.0f, 4.0f);
		SafeColor.B = FMath::Clamp(SafeColor.B, 0.0f, 4.0f);
		SafeColor.A = 1.0f;

		if (const int32* ExistingIdx = SlotToIndex.Find(CanonicalSlot))
		{
			OutEntries[*ExistingIdx].Color = SafeColor;
		}
		else if (OutEntries.Num() < MaxCustomizeColorEntries)
		{
			FScrubbyPartColorEntry CleanEntry;
			CleanEntry.SlotName = CanonicalSlot;
			CleanEntry.Color = SafeColor;
			const int32 NewIdx = OutEntries.Add(MoveTemp(CleanEntry));
			SlotToIndex.Add(CanonicalSlot, NewIdx);
		}
	}

	return OutEntries;
}

void UScrubbyCustomizeAppearanceComponent::ApplyPartColorsToMesh(
	USkeletalMeshComponent* TargetMesh,
	const TArray<FScrubbyPartColorEntry>& PartColors,
	FName InColorParamName)
{
	if (!IsValid(TargetMesh) || PartColors.IsEmpty() || InColorParamName.IsNone())
	{
		return;
	}

	for (const FScrubbyPartColorEntry& Entry : PartColors)
	{
		const FName CanonicalSlot = CanonicalizePartSlotName(Entry.SlotName);
		if (CanonicalSlot.IsNone())
		{
			continue;
		}

		const int32 MatIdx = TargetMesh->GetMaterialIndex(CanonicalSlot);
		if (MatIdx == INDEX_NONE)
		{
			continue;
		}

		UMaterialInterface* CurrentMat = TargetMesh->GetMaterial(MatIdx);
		UMaterialInstanceDynamic* DynMat = Cast<UMaterialInstanceDynamic>(CurrentMat);
		if (!DynMat)
		{
			DynMat = TargetMesh->CreateAndSetMaterialInstanceDynamic(MatIdx);
		}

		if (DynMat)
		{
			DynMat->SetVectorParameterValue(InColorParamName, Entry.Color);
		}
	}
}

void UScrubbyCustomizeAppearanceComponent::ResetMeshDynamicMaterialsToOriginal() const
{
	USkeletalMeshComponent* TargetMesh = ResolveOwnerCharacterMesh();
	if (!IsValid(TargetMesh))
	{
		return;
	}

	const int32 NumMats = TargetMesh->GetNumMaterials();
	for (int32 MatIdx = 0; MatIdx < NumMats; ++MatIdx)
	{
		if (const UMaterialInstanceDynamic* DynMat = Cast<UMaterialInstanceDynamic>(TargetMesh->GetMaterial(MatIdx)))
		{
			if (DynMat->Parent)
			{
				TargetMesh->SetMaterial(MatIdx, DynMat->Parent);
			}
		}
	}
}

void UScrubbyCustomizeAppearanceComponent::ApplyReplicatedColorsToMesh() const
{
	if (ReplicatedPartColors.IsEmpty())
	{
		return;
	}

	ApplyPartColorsToMesh(ResolveOwnerCharacterMesh(), ReplicatedPartColors, ColorParameterName);
}

void UScrubbyCustomizeAppearanceComponent::OnRep_ReplicatedPartColors()
{
	if (ReplicatedPartColors.IsEmpty())
	{
		ResetMeshDynamicMaterialsToOriginal();
	}
	else
	{
		ApplyReplicatedColorsToMesh();
	}

	OnPartColorsUpdated.Broadcast(ReplicatedPartColors);
}

void UScrubbyCustomizeAppearanceComponent::SetAndSavePartColors(const TMap<FName, FLinearColor>& SlotColorMap)
{
	TArray<FScrubbyPartColorEntry> RawEntries;
	RawEntries.Reserve(SlotColorMap.Num());
	for (const TPair<FName, FLinearColor>& Pair : SlotColorMap)
	{
		FScrubbyPartColorEntry Entry;
		Entry.SlotName = Pair.Key;
		Entry.Color = Pair.Value;
		RawEntries.Add(MoveTemp(Entry));
	}

	const TArray<FScrubbyPartColorEntry> CleanEntries = SanitizeColorEntries(RawEntries);

	if (IsOwnerLocallyControlled() || GetNetMode() != NM_DedicatedServer)
	{
		UScrubbyCustomizeSaveGame* SaveObj = Cast<UScrubbyCustomizeSaveGame>(
			UGameplayStatics::CreateSaveGameObject(UScrubbyCustomizeSaveGame::StaticClass()));
		if (SaveObj)
		{
			SaveObj->SavedPartColors = CleanEntries;
			UGameplayStatics::SaveGameToSlot(SaveObj, SaveSlotName, SaveUserIndex);
		}
	}

	if (IsOwnerLocallyControlled() || GetOwnerRole() == ROLE_Authority)
	{
		bHasSyncedLocalSave = true;
		Server_SetPartColors(CleanEntries);
	}
}

void UScrubbyCustomizeAppearanceComponent::SetAndSavePartColor(FName SlotName, FLinearColor NewColor)
{
	const FName CanonicalSlot = CanonicalizePartSlotName(SlotName);
	if (CanonicalSlot.IsNone())
	{
		return;
	}

	TMap<FName, FLinearColor> MergedMap = GetReplicatedPartColorsMap();
	if (MergedMap.IsEmpty())
	{
		MergedMap = LoadSavedPartColorsMap(SaveSlotName, SaveUserIndex);
	}
	MergedMap.Add(CanonicalSlot, NewColor);
	SetAndSavePartColors(MergedMap);
}

void UScrubbyCustomizeAppearanceComponent::LoadAndSyncSavedColors()
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	if (!UGameplayStatics::DoesSaveGameExist(SaveSlotName, SaveUserIndex))
	{
		return;
	}

	if (const UScrubbyCustomizeSaveGame* LoadedSave = Cast<UScrubbyCustomizeSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, SaveUserIndex)))
	{
		const TArray<FScrubbyPartColorEntry> CleanEntries = SanitizeColorEntries(LoadedSave->SavedPartColors);
		bHasSyncedLocalSave = true;
		if (!CleanEntries.IsEmpty())
		{
			Server_SetPartColors(CleanEntries);
		}
	}
}

void UScrubbyCustomizeAppearanceComponent::ClearSavedColorsAndReset()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, SaveUserIndex))
	{
		UGameplayStatics::DeleteGameInSlot(SaveSlotName, SaveUserIndex);
	}

	if (IsOwnerLocallyControlled() || GetOwnerRole() == ROLE_Authority)
	{
		bHasSyncedLocalSave = true;
		Server_SetPartColors(TArray<FScrubbyPartColorEntry>());
	}
}

void UScrubbyCustomizeAppearanceComponent::TrySyncSavedColorsForLocalOwner()
{
	if (bHasSyncedLocalSave)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
		}
		return;
	}

	if (IsOwnerLocallyControlled())
	{
		LoadAndSyncSavedColors();
		bHasSyncedLocalSave = true;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
		}
		return;
	}

	++InitialSyncAttempts;
	if (InitialSyncAttempts >= MaxInitialSyncAttempts)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(InitialSyncTimerHandle);
		}
	}
}

TMap<FName, FLinearColor> UScrubbyCustomizeAppearanceComponent::GetReplicatedPartColorsMap() const
{
	TMap<FName, FLinearColor> OutMap;
	OutMap.Reserve(ReplicatedPartColors.Num());
	for (const FScrubbyPartColorEntry& Entry : ReplicatedPartColors)
	{
		if (!Entry.SlotName.IsNone())
		{
			OutMap.Add(Entry.SlotName, Entry.Color);
		}
	}
	return OutMap;
}

TMap<FName, FLinearColor> UScrubbyCustomizeAppearanceComponent::LoadSavedPartColorsMap(const FString& InSaveSlotName, int32 InUserIndex)
{
	TMap<FName, FLinearColor> OutMap;
	if (!UGameplayStatics::DoesSaveGameExist(InSaveSlotName, InUserIndex))
	{
		return OutMap;
	}

	if (const UScrubbyCustomizeSaveGame* LoadedSave = Cast<UScrubbyCustomizeSaveGame>(UGameplayStatics::LoadGameFromSlot(InSaveSlotName, InUserIndex)))
	{
		const TArray<FScrubbyPartColorEntry> CleanEntries = SanitizeColorEntries(LoadedSave->SavedPartColors);
		OutMap.Reserve(CleanEntries.Num());
		for (const FScrubbyPartColorEntry& Entry : CleanEntries)
		{
			OutMap.Add(Entry.SlotName, Entry.Color);
		}
	}
	return OutMap;
}

bool UScrubbyCustomizeAppearanceComponent::SavePartColorsMap(
	const TMap<FName, FLinearColor>& SlotColorMap,
	const FString& InSaveSlotName,
	int32 InUserIndex)
{
	TArray<FScrubbyPartColorEntry> RawEntries;
	RawEntries.Reserve(SlotColorMap.Num());
	for (const TPair<FName, FLinearColor>& Pair : SlotColorMap)
	{
		FScrubbyPartColorEntry Entry;
		Entry.SlotName = Pair.Key;
		Entry.Color = Pair.Value;
		RawEntries.Add(MoveTemp(Entry));
	}

	UScrubbyCustomizeSaveGame* SaveObj = Cast<UScrubbyCustomizeSaveGame>(
		UGameplayStatics::CreateSaveGameObject(UScrubbyCustomizeSaveGame::StaticClass()));
	if (!SaveObj)
	{
		return false;
	}

	SaveObj->SavedPartColors = SanitizeColorEntries(RawEntries);
	return UGameplayStatics::SaveGameToSlot(SaveObj, InSaveSlotName, InUserIndex);
}

bool UScrubbyCustomizeAppearanceComponent::Server_SetPartColors_Validate(const TArray<FScrubbyPartColorEntry>& NewPartColors)
{
	return NewPartColors.Num() <= MaxCustomizeColorEntries;
}

void UScrubbyCustomizeAppearanceComponent::Server_SetPartColors_Implementation(const TArray<FScrubbyPartColorEntry>& NewPartColors)
{
	ReplicatedPartColors = SanitizeColorEntries(NewPartColors);

	// Listen-server parity: explicitly invoke OnRep on the server right after mutating replicated state.
	OnRep_ReplicatedPartColors();
}
