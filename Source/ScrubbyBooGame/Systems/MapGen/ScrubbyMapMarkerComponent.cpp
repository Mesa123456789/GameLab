// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/MapGen/ScrubbyMapMarkerComponent.h"

UScrubbyMapMarkerComponent::UScrubbyMapMarkerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetHiddenInGame(true);
	bVisualizeComponent = true;
}
