// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "ScrubbyVoiceChatTypes.generated.h"

class APlayerState;

SCRUBBYBOOGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogScrubbyVoiceChat, Log, All);

/**
 * Local microphone transmission mode for ScrubbyBoo voice chat.
 */
UENUM(BlueprintType)
enum class EScrubbyVoiceInputMode : uint8
{
	/** Microphone stays active continuously above the configured noise gate threshold. */
	OpenMic UMETA(DisplayName = "Open Mic"),

	/** Microphone transmits only while the Push-to-Talk input is held. */
	PushToTalk UMETA(DisplayName = "Push To Talk")
};

/**
 * Voice routing channel controlling spatialization and dead/spectator isolation.
 */
UENUM(BlueprintType)
enum class EScrubbyVoiceChannel : uint8
{
	/** 3D spatialized proximity voice with wall occlusion; audible to nearby players and Ghost AI hearing. */
	ProximityAlive UMETA(DisplayName = "Proximity (Alive)"),

	/** 2D global spectator chat; dead players hear everyone and talk only to other dead players (ghosts ignore). */
	DeadSpectator UMETA(DisplayName = "Dead / Spectator (Global 2D)"),

	/** 2D global channel (optional override for lobby or pre-game areas). */
	GlobalLobby UMETA(DisplayName = "Global 2D (Lobby)")
};

/**
 * Persisted local player voice chat preferences saved in GameUserSettings.ini.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyVoiceChatUserSettings
{
	GENERATED_BODY()

	/** Active microphone transmission mode (Open Mic with noise gate by default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceInputMode InputMode = EScrubbyVoiceInputMode::OpenMic;

	/** Minimum microphone noise gate threshold passed to VOIPStatics (0.0 - 0.5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceChat", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float NoiseGateThreshold = 0.04f;

	/** Master incoming voice multiplier applied to all remote players (0.0 - 2.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceChat", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float MasterVoiceVolume = 1.0f;

	/** When true, local player's microphone transmission is muted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceChat")
	bool bIsSelfMuted = false;
};

/**
 * Snapshot entry for populating Pause Menu / Scoreboard player voice mute & volume lists in UMG.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyVoicePlayerEntry
{
	GENERATED_BODY()

	/** PlayerState of the represented player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	TObjectPtr<APlayerState> PlayerState = nullptr;

	/** Stable UniqueNetId string used as the persistence key for per-player mute/volume. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	FString NetIdString;

	/** Display name of the player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	FString DisplayName;

	/** True when this entry represents the local player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	bool bIsLocalPlayer = false;

	/** True while this player is currently transmitting/speaking above threshold. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	bool bIsSpeaking = false;

	/** Smoothed speaking amplitude in the 0.0 - 1.0 range. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	float VoiceAmplitude = 0.0f;

	/** Active voice channel for this player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	EScrubbyVoiceChannel VoiceChannel = EScrubbyVoiceChannel::ProximityAlive;

	/** True if the player has muted their own microphone. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	bool bIsSelfMuted = false;

	/** True if the local user has muted this remote player. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	bool bIsMutedLocally = false;

	/** Per-player local volume multiplier (0.0 - 2.0). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|VoiceChat")
	float VolumeMultiplier = 1.0f;
};
