// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceChat/ScrubbyVOIPTalker.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundEffectSource.h"

void UScrubbyVOIPTalker::OnTalkingBegin(UAudioComponent* AudioComponent)
{
	ActiveAudioComponent = AudioComponent;
	bIsCurrentlyTalking = true;

	if (AudioComponent)
	{
		AudioComponent->bAllowSpatialization = bDesiredSpatialization;
		ApplyVolumeToActiveAudioComponent();
	}

	Super::OnTalkingBegin(AudioComponent);

	if (OnTalkingStateChangedNative)
	{
		OnTalkingStateChangedNative(true);
	}
}

void UScrubbyVOIPTalker::OnTalkingEnd()
{
	bIsCurrentlyTalking = false;
	ActiveAudioComponent.Reset();

	Super::OnTalkingEnd();

	if (OnTalkingStateChangedNative)
	{
		OnTalkingStateChangedNative(false);
	}
}

void UScrubbyVOIPTalker::SetLiveVolumeMultiplier(float NewMultiplier)
{
	PendingVolumeMultiplier = FMath::Clamp(NewMultiplier, 0.0f, 4.0f);
	ApplyVolumeToActiveAudioComponent();
}

void UScrubbyVOIPTalker::ApplyLiveAudioSettings(
	bool bSpatialize,
	USceneComponent* AttachComponent,
	USoundAttenuation* InAttenuation,
	USoundEffectSourcePresetChain* InEffectChain)
{
	bDesiredSpatialization = bSpatialize;
	Settings.ComponentToAttachTo = bSpatialize ? AttachComponent : nullptr;
	Settings.AttenuationSettings = bSpatialize ? InAttenuation : nullptr;
	Settings.SourceEffectChain = InEffectChain;

	if (UAudioComponent* AudioComp = ActiveAudioComponent.Get())
	{
		AudioComp->bAllowSpatialization = bSpatialize;
		AudioComp->SetAttenuationSettings(Settings.AttenuationSettings);
		AudioComp->SetSourceEffectChain(Settings.SourceEffectChain);

		if (bSpatialize && AttachComponent)
		{
			AudioComp->AttachToComponent(AttachComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
		else
		{
			AudioComp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}

		ApplyVolumeToActiveAudioComponent();
	}
}

void UScrubbyVOIPTalker::ApplyVolumeToActiveAudioComponent()
{
	if (UAudioComponent* AudioComp = ActiveAudioComponent.Get())
	{
		AudioComp->SetVolumeMultiplier(PendingVolumeMultiplier);
	}
}
