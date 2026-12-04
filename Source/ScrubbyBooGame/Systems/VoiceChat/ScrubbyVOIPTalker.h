// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Net/VoiceConfig.h"
#include "ScrubbyVOIPTalker.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundEffectSourcePresetChain;

/**
 * Custom UVOIPTalker subclass providing live AudioComponent access for per-player volume scaling,
 * mid-speech 3D/2D spatialization switching, and instant talking start/end notifications.
 */
UCLASS(ClassGroup = (ScrubbyBoo), meta = (BlueprintSpawnableComponent))
class SCRUBBYBOOGAME_API UScrubbyVOIPTalker : public UVOIPTalker
{
	GENERATED_BODY()

public:
	/** Native callback fired when remote VOIP playback starts or stops on this talker. */
	TFunction<void(bool /*bIsTalking*/)> OnTalkingStateChangedNative;

	virtual void OnTalkingBegin(UAudioComponent* AudioComponent) override;
	virtual void OnTalkingEnd() override;

	/** Updates volume multiplier immediately on the active AudioComponent (if playing) and stores it for future speech. */
	void SetLiveVolumeMultiplier(float NewMultiplier);

	/** Updates spatialization, attenuation, attachment, and source effects both on Settings and on any active AudioComponent. */
	void ApplyLiveAudioSettings(
		bool bSpatialize,
		USceneComponent* AttachComponent,
		USoundAttenuation* InAttenuation,
		USoundEffectSourcePresetChain* InEffectChain);

	/** Returns true while this talker's remote voice stream is actively playing. */
	bool IsTalkingActive() const { return bIsCurrentlyTalking; }

	/** Returns the cached active AudioComponent driving this talker, if any. */
	UAudioComponent* GetActiveAudioComponent() const { return ActiveAudioComponent.Get(); }

private:
	void ApplyVolumeToActiveAudioComponent();

	TWeakObjectPtr<UAudioComponent> ActiveAudioComponent;
	bool bIsCurrentlyTalking = false;
	bool bDesiredSpatialization = true;
	float PendingVolumeMultiplier = 1.0f;
};
