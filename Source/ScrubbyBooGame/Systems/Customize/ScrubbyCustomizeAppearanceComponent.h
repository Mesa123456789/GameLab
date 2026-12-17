// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Systems/Customize/ScrubbyCustomizeTypes.h"
#include "ScrubbyCustomizeAppearanceComponent.generated.h"

class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnScrubbyPartColorsUpdated, const TArray<FScrubbyPartColorEntry>&, NewPartColors);

/**
 * Modular, server-authoritative replicated appearance customization component.
 * Attach to BP_PlayerFoundation (alongside MainCha__2_) to replicate all 7 part colors
 * (Body, Hat, Shirt, Collar, Apron, Pan, Shoes) across Server, Owning Client, Remote Clients,
 * Late Joiners, ServerTravel, and spawned AScrubbyDownedBodyBase ragdolls.
 */
UCLASS(Blueprintable, ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyCustomizeAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScrubbyCustomizeAppearanceComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fires on Server and all Clients whenever replicated part colors update and apply to the mesh. */
	UPROPERTY(BlueprintAssignable, Category = "ScrubbyBoo|Customize")
	FOnScrubbyPartColorsUpdated OnPartColorsUpdated;

	/** Owning-client call saving all slot colors locally and replicating them to the Server & all teammates. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	void SetAndSavePartColors(const TMap<FName, FLinearColor>& SlotColorMap);

	/** Owning-client convenience call updating and saving a single part slot color and syncing to Server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	void SetAndSavePartColor(FName SlotName, FLinearColor NewColor);

	/** Owning-client helper loading saved colors from disk and syncing them to Server & teammates. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	void LoadAndSyncSavedColors();

	/** Owning-client helper clearing saved colors, resetting mesh slots to default materials, and syncing to Server. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	void ClearSavedColorsAndReset();

	/** Returns the currently replicated part colors as a SlotName -> Color map. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Customize")
	TMap<FName, FLinearColor> GetReplicatedPartColorsMap() const;

	/** Loads saved part colors directly from SaveSlotName (safe to call from UI in MainMenu/Lobby). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Customize")
	static TMap<FName, FLinearColor> LoadSavedPartColorsMap(const FString& InSaveSlotName = TEXT("ScrubbyBoo_CustomizeMP"), int32 InUserIndex = 0);

	/** Saves a SlotName -> Color map directly to InSaveSlotName (safe to call from MainMenu UI without a Pawn). */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	static bool SavePartColorsMap(
		const TMap<FName, FLinearColor>& SlotColorMap,
		const FString& InSaveSlotName = TEXT("ScrubbyBoo_CustomizeMP"),
		int32 InUserIndex = 0);

	/** Applies PartColors via Dynamic Material Instances to matching named slots on TargetMesh. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Customize")
	static void ApplyPartColorsToMesh(
		USkeletalMeshComponent* TargetMesh,
		const TArray<FScrubbyPartColorEntry>& PartColors,
		FName InColorParamName = FName(TEXT("Color")));

	/** Canonicalizes UI tab/part names (e.g., "Pants" -> "Pan") to match MainCha__2_ material slot names. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Customize")
	static FName CanonicalizePartSlotName(FName RawSlotName);

protected:
	/** Vector parameter name inside MainCha__2_ materials (default "Color"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Customize")
	FName ColorParameterName = FName(TEXT("Color"));

	/** Local SaveGame slot name used for persisting part colors across launches and travel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Customize")
	FString SaveSlotName = TEXT("ScrubbyBoo_CustomizeMP");

	/** SaveGame user index (default 0). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Customize", meta = (ClampMin = "0"))
	int32 SaveUserIndex = 0;

	/** When true, the locally controlled owner automatically loads its SaveGame and syncs to Server on BeginPlay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Customize")
	bool bAutoLoadAndSyncOnBeginPlay = true;

	/** Replicated array of customized part slot colors applied on Server, Owning Client, Remote Proxies, and Late Joiners. */
	UPROPERTY(ReplicatedUsing = OnRep_ReplicatedPartColors, BlueprintReadOnly, Category = "ScrubbyBoo|Customize")
	TArray<FScrubbyPartColorEntry> ReplicatedPartColors;

	UFUNCTION()
	void OnRep_ReplicatedPartColors();

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetPartColors(const TArray<FScrubbyPartColorEntry>& NewPartColors);

private:
	bool IsOwnerLocallyControlled() const;
	USkeletalMeshComponent* ResolveOwnerCharacterMesh() const;
	void ApplyReplicatedColorsToMesh() const;
	void ResetMeshDynamicMaterialsToOriginal() const;
	void TrySyncSavedColorsForLocalOwner();

	static TArray<FScrubbyPartColorEntry> SanitizeColorEntries(const TArray<FScrubbyPartColorEntry>& InEntries);

	FTimerHandle InitialSyncTimerHandle;
	int32 InitialSyncAttempts = 0;
	bool bHasSyncedLocalSave = false;
};
