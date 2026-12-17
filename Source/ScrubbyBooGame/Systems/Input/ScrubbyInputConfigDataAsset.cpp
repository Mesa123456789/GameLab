// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Input/ScrubbyInputConfigDataAsset.h"

#include "InputMappingContext.h"

TArray<UInputMappingContext*> UScrubbyInputConfigDataAsset::GetAllConfiguredMappingContexts() const
{
	TArray<UInputMappingContext*> Result;

	auto AddUniqueContext = [&Result](UInputMappingContext* Context)
	{
		if (Context)
		{
			Result.AddUnique(Context);
		}
	};

	AddUniqueContext(GameplayMappingContext);
	AddUniqueContext(SpiritMappingContext);
	AddUniqueContext(UIMappingContext);

	for (const TObjectPtr<UInputMappingContext>& ExtraContext : AdditionalDefaultContexts)
	{
		AddUniqueContext(ExtraContext.Get());
	}

	return Result;
}
