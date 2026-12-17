// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Systems/Director/ScrubbyChaosDirectorTypes.h"
#include "ScrubbyJobCatalogDataAsset.generated.h"

class UScrubbyMapThemeDataAsset;
class UTexture2D;
class UWorld;

/**
 * Designer-authored mission contract/map entry for the Lobby Job Board (#02).
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyJobDefinition
{
	GENERATED_BODY()

	/** Unique identifier for this job/map contract (e.g., "Job_Mansion", "Test_Cleaning"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FName JobId = NAME_None;

	/** Player-facing map/contract title shown on the Job Board & loading HUD. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FText DisplayName;

	/** Short mission briefing/flavor description shown on the Job Board. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs", meta = (MultiLine = true))
	FText Description;

	/** Optional preview thumbnail displayed in WBP_JobBoard / WBP_JobBoardWorldDisplay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	TSoftObjectPtr<UTexture2D> PreviewThumbnail;

	/** Unreal map asset to ServerTravel into (automatically tracks map renames/moves). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	TSoftObjectPtr<UWorld> MapAsset;

	/** Optional procedural map theme DataAsset used when MapAsset is the shared procedural level. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	TSoftObjectPtr<UScrubbyMapThemeDataAsset> MapTheme;

	/** Coin payout multiplier applied to BaseWinCoins upon completing this contract. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float RewardMultiplier = 1.0f;

	/** When true, marks this entry as a dev/test map (excluded automatically in Shipping builds or when bIncludeTestMaps is false). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	bool bIsTestMap = false;

	/** Returns true when this job has a valid non-none JobId and assigned MapAsset. */
	bool IsValidDefinition() const
	{
		return !JobId.IsNone() && !MapAsset.IsNull();
	}

	/** Returns the clean long package name (e.g., "/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning") for ServerTravel. */
	FString GetMapPackagePath() const
	{
		return MapAsset.ToSoftObjectPath().GetLongPackageName();
	}
};

/**
 * Server-side snapshot of the active Job carried across Lobby -> Match ServerTravel.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyPendingJobTransit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	bool bHasPendingJob = false;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FName JobId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FString MapPackagePath;

	/** Optional procedural theme path carried across ServerTravel for single-level theme switching. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FSoftObjectPath MapThemePath;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	EScrubbyMissionDifficulty Difficulty = EScrubbyMissionDifficulty::Easy;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	int32 MatchSeed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	float RewardMultiplier = 1.0f;
};

/**
 * DataAsset defining all playable contracts/maps for the Lobby Job Board (#02) and safe ServerTravel.
 */
UCLASS(BlueprintType)
class SCRUBBYBOOGAME_API UScrubbyJobCatalogDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** JobId automatically selected when the Lobby opens (falls back to first available job if unset). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	FName DefaultJobId = NAME_None;

	/** When true (and not in a Shipping build), includes jobs flagged as bIsTestMap. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	bool bIncludeTestMaps = true;

	/** List of contracts/maps configured by designers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ScrubbyBoo|Lobby|Jobs")
	TArray<FScrubbyJobDefinition> Jobs;

	/** Returns all valid, enabled jobs filtered by bIncludeTestMaps (test maps are always excluded in Shipping). */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	TArray<FScrubbyJobDefinition> GetAvailableJobs() const;

	/** Looks up an available job by JobId. Returns true if found. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	bool FindJobById(FName JobId, FScrubbyJobDefinition& OutJob) const;

	/** Looks up a job matching a map package/object path. Returns true if found. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	bool FindJobByMapPath(const FString& MapPath, FScrubbyJobDefinition& OutJob) const;

	/** Resolves DefaultJobId or falls back to the first available job. Returns true if a valid job exists. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	bool GetDefaultJob(FScrubbyJobDefinition& OutJob) const;

	/** Blueprint helper returning the ServerTravel-ready long package path for Job.MapAsset. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Lobby|Jobs")
	static FString GetJobMapPackagePath(const FScrubbyJobDefinition& Job);
};
