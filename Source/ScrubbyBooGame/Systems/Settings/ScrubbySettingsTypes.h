// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Logging/LogMacros.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "ScrubbySettingsTypes.generated.h"

SCRUBBYBOOGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogScrubbySettings, Log, All);

/**
 * Window presentation modes exposed in the Display settings tab.
 */
UENUM(BlueprintType)
enum class EScrubbyWindowMode : uint8
{
	/** Exclusive fullscreen presentation. */
	Fullscreen UMETA(DisplayName = "Fullscreen"),

	/** Borderless window matching desktop dimensions. */
	WindowedFullscreen UMETA(DisplayName = "Windowed Fullscreen"),

	/** Standard resizable/bordered window. */
	Windowed UMETA(DisplayName = "Windowed")
};

/**
 * Overall graphics scalability presets mapped to Unreal scalability levels.
 */
UENUM(BlueprintType)
enum class EScrubbyQualityPreset : uint8
{
	Low = 0 UMETA(DisplayName = "Low"),
	Medium = 1 UMETA(DisplayName = "Medium"),
	High = 2 UMETA(DisplayName = "High"),
	Epic = 3 UMETA(DisplayName = "Epic"),
	Custom = 4 UMETA(DisplayName = "Custom")
};

/**
 * Input activation style for actions such as Sprint and Crouch.
 */
UENUM(BlueprintType)
enum class EScrubbyInputToggleMode : uint8
{
	/** Active only while the input key/button is held down. */
	Hold UMETA(DisplayName = "Hold"),

	/** Press once to enable, press again to disable. */
	Toggle UMETA(DisplayName = "Toggle")
};

/**
 * Color vision deficiency correction modes exposed in the Accessibility tab.
 */
UENUM(BlueprintType)
enum class EScrubbyColorblindMode : uint8
{
	Normal UMETA(DisplayName = "Normal (Off)"),
	Deuteranope UMETA(DisplayName = "Deuteranopia (Red-Green)"),
	Protanope UMETA(DisplayName = "Protanopia (Red-Green)"),
	Tritanope UMETA(DisplayName = "Tritanopia (Blue-Yellow)")
};

/**
 * Player-friendly Voice Casting recognition quality preset mapped to local Whisper models.
 */
UENUM(BlueprintType)
enum class EScrubbyVoiceModelQuality : uint8
{
	Auto = 0 UMETA(DisplayName = "Auto"),
	Low = 1 UMETA(DisplayName = "Low (Fast)"),
	Medium = 2 UMETA(DisplayName = "Medium (Balanced)"),
	High = 3 UMETA(DisplayName = "High (Best Accuracy)")
};

/**
 * Supported screen resolution option formatted for UMG dropdowns.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyResolutionOption
{
	GENERATED_BODY()

	/** Pixel dimensions (width x height). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FIntPoint Resolution = FIntPoint(1920, 1080);

	/** Human-readable dropdown label (e.g. "1920 x 1080"). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FString DisplayLabel = TEXT("1920 x 1080");
};

/**
 * Display, camera, and scalability settings persisted across sessions.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyDisplaySettings
{
	GENERATED_BODY()

	/** Window presentation mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyWindowMode WindowMode = EScrubbyWindowMode::WindowedFullscreen;

	/** Screen resolution in pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	FIntPoint Resolution = FIntPoint(1920, 1080);

	/** Vertical sync toggle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bVSyncEnabled = false;

	/** Frame rate cap in FPS (0.0 = Unlimited). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float FrameRateLimit = 0.0f;

	/** Internal render resolution scale percentage (50.0 - 100.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "50.0", ClampMax = "100.0"))
	float ResolutionScalePercent = 100.0f;

	/** Overall quality preset (Custom when individual groups differ). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyQualityPreset OverallQuality = EScrubbyQualityPreset::High;

	/** View distance quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 ViewDistanceQuality = 2;

	/** Anti-aliasing quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 AntiAliasingQuality = 2;

	/** Shadow quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 ShadowQuality = 2;

	/** Global illumination quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 GlobalIlluminationQuality = 2;

	/** Reflection quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 ReflectionQuality = 2;

	/** Post-processing quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 PostProcessingQuality = 2;

	/** Texture quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 TextureQuality = 2;

	/** Visual effects quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 VisualEffectQuality = 2;

	/** Foliage quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 FoliageQuality = 2;

	/** Shading quality level (0 = Low .. 3 = Epic). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0", ClampMax = "4"))
	int32 ShadingQuality = 2;

	/** Display gamma / brightness multiplier (1.5 - 3.0, default 2.2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "1.5", ClampMax = "3.0"))
	float DisplayGamma = 2.2f;

	/** Enables or disables post-process motion blur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bMotionBlurEnabled = true;

	/** Horizontal camera field of view in degrees (70.0 - 110.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "70.0", ClampMax = "110.0"))
	float FieldOfView = 90.0f;
};

/**
 * Audio bus volume levels and background focus behavior.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyAudioSettings
{
	GENERATED_BODY()

	/** Master volume scalar (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MasterVolume = 1.0f;

	/** Sound effects volume scalar (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SFXVolume = 1.0f;

	/** Music volume scalar (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MusicVolume = 0.8f;

	/** Ambience / horror room-tone volume scalar (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AmbienceVolume = 1.0f;

	/** Incoming teammate voice chat multiplier (0.0 - 2.0, synced with UScrubbyVoiceChatSubsystem). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float VoiceChatVolume = 1.0f;

	/** When true, mutes game audio whenever the game window loses focus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bMuteWhenUnfocused = false;
};

/**
 * Controls, look sensitivity, and gameplay preference settings.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyControlsSettings
{
	GENERATED_BODY()

	/** Mouse/look sensitivity multiplier (0.1 - 3.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.1", ClampMax = "3.0"))
	float MouseSensitivity = 1.0f;

	/** Inverts vertical look input when true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bInvertMouseY = false;

	/** Inverts horizontal look input when true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bInvertMouseX = false;

	/** Hold or Toggle activation mode for Sprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyInputToggleMode SprintMode = EScrubbyInputToggleMode::Hold;

	/** Hold or Toggle activation mode for Crouch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyInputToggleMode CrouchMode = EScrubbyInputToggleMode::Toggle;

	/** Hold or Toggle activation mode for Grab (Left/Right hands; defaults to Hold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyInputToggleMode GrabMode = EScrubbyInputToggleMode::Hold;

	/** Head-bob intensity multiplier for Blueprint camera bob curves (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CameraBobScale = 1.0f;

	/** When true, HUD widgets may display an FPS counter overlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bShowFpsCounter = false;
};

/**
 * Visual, subtitle, and comfort accessibility settings.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyAccessibilitySettings
{
	GENERATED_BODY()

	/** Enables in-game and chant subtitles when true. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bSubtitlesEnabled = true;

	/** Subtitle font scale multiplier (0.75 - 1.5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.75", ClampMax = "1.5"))
	float SubtitleScale = 1.0f;

	/** Camera shake intensity multiplier (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ScreenShakeScale = 1.0f;

	/** When true, Blueprints should soften high-intensity horror flashes/strobes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	bool bReduceFlashes = false;

	/** Colorblind deficiency filter mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings")
	EScrubbyColorblindMode ColorblindMode = EScrubbyColorblindMode::Normal;

	/** Colorblind filter severity (0.0 - 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ColorblindSeverity = 0.0f;
};

/**
 * Snapshot of a single remappable Enhanced Input key binding for Settings UI rows.
 */
USTRUCT(BlueprintType)
struct SCRUBBYBOOGAME_API FScrubbyKeyBindingEntry
{
	GENERATED_BODY()

	/** Unique player-mappable key row name from the Input Mapping Context / Input Action. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FName MappingName = NAME_None;

	/** Localized display name shown in the Controls list. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FText DisplayName;

	/** Localized category label (e.g., Movement, Voice, Interaction). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FText DisplayCategory;

	/** Slot index for this binding (Primary = First, Secondary = Second, etc.). */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First;

	/** Currently bound key. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FKey CurrentKey;

	/** Default key defined by the Input Mapping Context. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	FKey DefaultKey;

	/** True when the player has customized this key away from its default. */
	UPROPERTY(BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	bool bIsCustomized = false;
};
