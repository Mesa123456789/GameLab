// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Stats/Stats.h"

/** Main log category used across the project */
DECLARE_LOG_CATEGORY_EXTERN(LogScrubbyBooGame, Log, All);

/** Project-wide profiling stat group (`stat ScrubbyBoo`) */
DECLARE_STATS_GROUP(TEXT("ScrubbyBoo"), STATGROUP_ScrubbyBoo, STATCAT_Advanced);