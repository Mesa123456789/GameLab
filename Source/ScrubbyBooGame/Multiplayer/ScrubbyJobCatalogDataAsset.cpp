// Copyright Epic Games, Inc. All Rights Reserved.

#include "Multiplayer/ScrubbyJobCatalogDataAsset.h"
#include "Misc/PackageName.h"

namespace
{
	FString NormalizeMapPackagePath(const FString& InPath)
	{
		FString Clean = InPath.TrimStartAndEnd();
		if (Clean.IsEmpty())
		{
			return Clean;
		}

		FString StripOptions;
		if (Clean.Split(TEXT("?"), &StripOptions, nullptr))
		{
			Clean = StripOptions;
		}

		if (FPackageName::IsValidObjectPath(Clean))
		{
			return FPackageName::ObjectPathToPackageName(Clean);
		}
		return Clean;
	}

	bool ShouldAllowJobEntry(const FScrubbyJobDefinition& Job, bool bIncludeTestMaps)
	{
		if (!Job.IsValidDefinition())
		{
			return false;
		}

#if UE_BUILD_SHIPPING
		if (Job.bIsTestMap)
		{
			return false;
		}
#else
		if (Job.bIsTestMap && !bIncludeTestMaps)
		{
			return false;
		}
#endif
		return true;
	}
}

TArray<FScrubbyJobDefinition> UScrubbyJobCatalogDataAsset::GetAvailableJobs() const
{
	TArray<FScrubbyJobDefinition> Result;
	Result.Reserve(Jobs.Num());
	for (const FScrubbyJobDefinition& Job : Jobs)
	{
		if (ShouldAllowJobEntry(Job, bIncludeTestMaps))
		{
			Result.Add(Job);
		}
	}
	return Result;
}

bool UScrubbyJobCatalogDataAsset::FindJobById(FName JobId, FScrubbyJobDefinition& OutJob) const
{
	if (JobId.IsNone())
	{
		return false;
	}

	for (const FScrubbyJobDefinition& Job : Jobs)
	{
		if (ShouldAllowJobEntry(Job, bIncludeTestMaps) && Job.JobId == JobId)
		{
			OutJob = Job;
			return true;
		}
	}

	return false;
}

bool UScrubbyJobCatalogDataAsset::FindJobByMapPath(const FString& MapPath, FScrubbyJobDefinition& OutJob) const
{
	const FString TargetPkg = NormalizeMapPackagePath(MapPath);
	if (TargetPkg.IsEmpty())
	{
		return false;
	}

	for (const FScrubbyJobDefinition& Job : Jobs)
	{
		if (!Job.IsValidDefinition())
		{
			continue;
		}

		if (NormalizeMapPackagePath(Job.GetMapPackagePath()).Equals(TargetPkg, ESearchCase::IgnoreCase))
		{
			OutJob = Job;
			return true;
		}
	}

	return false;
}

bool UScrubbyJobCatalogDataAsset::GetDefaultJob(FScrubbyJobDefinition& OutJob) const
{
	if (!DefaultJobId.IsNone() && FindJobById(DefaultJobId, OutJob))
	{
		return true;
	}

	for (const FScrubbyJobDefinition& Job : Jobs)
	{
		if (ShouldAllowJobEntry(Job, bIncludeTestMaps))
		{
			OutJob = Job;
			return true;
		}
	}

	return false;
}

FString UScrubbyJobCatalogDataAsset::GetJobMapPackagePath(const FScrubbyJobDefinition& Job)
{
	return Job.GetMapPackagePath();
}
