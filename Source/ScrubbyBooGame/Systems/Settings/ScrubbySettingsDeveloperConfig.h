// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ScrubbySettingsDeveloperConfig.generated.h"

class USoundClass;
class USoundMix;

/**
 * Project Settings -> Game -> ScrubbyBoo Settings.
 * Assign your SoundMix and SoundClass assets here so UScrubbySettingsSubsystem
 * drives Master, SFX, Music, Ambience, and Voice volume sliders automatically.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "ScrubbyBoo Settings"))
class SCRUBBYBOOGAME_API UScrubbySettingsDeveloperConfig : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Master SoundMix pushed onto the active world when audio settings apply. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundMix> MasterSoundMix;

	/** Root SoundClass driven by the Master Volume slider. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundClass> MasterSoundClass;

	/** SoundClass driven by the SFX Volume slider. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundClass> SFXSoundClass;

	/** SoundClass driven by the Music Volume slider. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundClass> MusicSoundClass;

	/** SoundClass driven by the Ambience Volume slider. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundClass> AmbienceSoundClass;

	/** Optional SoundClass driven by the Voice Chat Volume slider (alongside VOIPTalker volume). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Audio Routing")
	TSoftObjectPtr<USoundClass> VoiceSoundClass;

	/** Default horizontal camera field of view (degrees) used on first launch or Reset to Defaults. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Defaults", meta = (ClampMin = "70.0", ClampMax = "110.0"))
	float DefaultFieldOfView = 90.0f;

	/** Default display gamma value used on first launch or Reset to Defaults. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Defaults", meta = (ClampMin = "1.5", ClampMax = "3.0"))
	float DefaultDisplayGamma = 2.2f;
};
