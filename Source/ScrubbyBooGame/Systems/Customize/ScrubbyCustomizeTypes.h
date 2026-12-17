// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScrubbyCustomizeTypes.generated.h"

/** Replicated color entry pairing a MainCha__2_ material slot name with its customized color. */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyPartColorEntry
{
	GENERATED_BODY()

	/** Material slot name on the character mesh (Body, Hat, Shirt, Collar, Apron, Pan, Shoes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Customize")
	FName SlotName = NAME_None;

	/** Applied RGBA color for the material's Color vector parameter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Customize")
	FLinearColor Color = FLinearColor::White;
};
