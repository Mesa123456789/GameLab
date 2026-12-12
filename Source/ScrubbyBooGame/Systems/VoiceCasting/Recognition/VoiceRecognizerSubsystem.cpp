// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Recognition/VoiceRecognizerSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Base64.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "ScrubbyBooGame.h"
#include "Systems/VoiceCasting/Matching/VoiceTextNormalizer.h"
#include "Systems/VoiceCasting/Recognition/VoiceRecognizerBackend.h"
#include "Systems/VoiceCasting/Recognition/WhisperLocalBackend.h"
#include "UnrealClient.h"

DECLARE_CYCLE_STAT(TEXT("VoiceRecognizer Tick"), STAT_ScrubbyVoiceRecognizerTick, STATGROUP_ScrubbyBoo);

TArray<TWeakObjectPtr<UVoiceRecognizerSubsystem>> UVoiceRecognizerSubsystem::LiveInstances;

namespace
{
	FString MakeAsciiMeterBar(float Normalized01, int32 Width = 20)
	{
		const int32 Filled = FMath::Clamp(FMath::RoundToInt(Normalized01 * Width), 0, Width);
		FString Bar;
		Bar.Reserve(Width + 2);
		Bar.AppendChar(TEXT('['));
		for (int32 i = 0; i < Width; ++i)
		{
			Bar.AppendChar(i < Filled ? TEXT('#') : TEXT('-'));
		}
		Bar.AppendChar(TEXT(']'));
		return Bar;
	}

	const TCHAR* LexToString(EVoiceVADState State)
	{
		switch (State)
		{
		case EVoiceVADState::Silence: return TEXT("Silence");
		case EVoiceVADState::Speech: return TEXT("SPEECH");
		case EVoiceVADState::Hangover: return TEXT("Hangover");
		default: return TEXT("Unknown");
		}
	}

	const TCHAR* LexToString(EVoiceBackendState State)
	{
		switch (State)
		{
		case EVoiceBackendState::Uninitialized: return TEXT("Uninitialized");
		case EVoiceBackendState::Initializing: return TEXT("Initializing");
		case EVoiceBackendState::Ready: return TEXT("Ready");
		case EVoiceBackendState::Busy: return TEXT("Busy");
		case EVoiceBackendState::Degraded: return TEXT("Degraded");
		case EVoiceBackendState::NotAvailable: return TEXT("NotAvailable");
		case EVoiceBackendState::Error: return TEXT("Error");
		default: return TEXT("Unknown");
		}
	}

	const TCHAR* LexToString(EVoicePerformanceTier Tier)
	{
		switch (Tier)
		{
		case EVoicePerformanceTier::Auto: return TEXT("Auto");
		case EVoicePerformanceTier::HighQualityGPU: return TEXT("HighGPU");
		case EVoicePerformanceTier::BalancedCPU: return TEXT("BalancedCPU");
		case EVoicePerformanceTier::FastCPU: return TEXT("FastCPU");
		default: return TEXT("Unknown");
		}
	}
}

UVoiceRecognizerSubsystem::UVoiceRecognizerSubsystem() = default;
UVoiceRecognizerSubsystem::~UVoiceRecognizerSubsystem() = default;

void UVoiceRecognizerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bIsSubsystemInitialized = true;
	LiveInstances.AddUnique(this);

	VAD.Configure(ActiveVADConfig);
	LoadSavedInputDevicePreference();

	if (!IsRunningDedicatedServer())
	{
		AudioCapture.EnsureStreamOpenAsync(SelectedInputDeviceIndex);
	}

	TUniquePtr<FWhisperLocalBackend> WhisperBackend = MakeUnique<FWhisperLocalBackend>();
	WhisperBackend->SetTranscriptCallback(IVoiceRecognizerBackend::FOnTranscriptResult::CreateUObject(this, &UVoiceRecognizerSubsystem::HandleBackendTranscript));
	WhisperBackend->SetStatusCallback(IVoiceRecognizerBackend::FOnBackendStatusChanged::CreateUObject(this, &UVoiceRecognizerSubsystem::HandleBackendStatus));
	WhisperBackend->ProbeCapabilities();
	LocalBackend = MoveTemp(WhisperBackend);

	LoadSavedPerformanceTier();
	LoadSavedModelAndGpuOverrides();
	LoadStreamerSafeMode();
	LoadSavedCustomIncantations();
	LoadSavedEquippedSpells();
	LoadSavedPreferredLanguage();
	LoadSavedCastInputMode();
	RegisterConsoleCommands();

	FString InitialModel;
	bool bInitialGpu = false;
	ResolveEffectiveBackendSettings(InitialModel, bInitialGpu);
	LocalBackend->SetUseGpu(bInitialGpu);
	InitializeBackend(InitialModel);
}

void UVoiceRecognizerSubsystem::Deinitialize()
{
	StopListening(false);
	UnregisterConsoleCommands();
	AudioCapture.Shutdown();

	if (LocalBackend.IsValid())
	{
		LocalBackend->SetTranscriptCallback(IVoiceRecognizerBackend::FOnTranscriptResult());
		LocalBackend->SetStatusCallback(IVoiceRecognizerBackend::FOnBackendStatusChanged());
		LocalBackend->Shutdown();
		LocalBackend.Reset();
	}

	LiveInstances.RemoveAll([this](const TWeakObjectPtr<UVoiceRecognizerSubsystem>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == this;
	});

	bIsSubsystemInitialized = false;
	Super::Deinitialize();
}

TStatId UVoiceRecognizerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVoiceRecognizerSubsystem, STATGROUP_Tickables);
}

bool UVoiceRecognizerSubsystem::IsTickable() const
{
	return !IsTemplate() && bIsSubsystemInitialized && (bIsListening || bDebugOverlayEnabled);
}

void UVoiceRecognizerSubsystem::Tick(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UVoiceRecognizerSubsystem_Tick);
	SCOPE_CYCLE_COUNTER(STAT_ScrubbyVoiceRecognizerTick);

	if (!bIsSubsystemInitialized)
	{
		return;
	}

	if (bIsListening)
	{
		const bool bAllowAudio = !bCaptureOnlyWhenViewportFocused || IsGameViewportFocused();
		AudioCapture.SetAcceptAudio(bAllowAudio);

		DrainScratchBuffer.Reset();
		if (AudioCapture.DrainSamples16k(DrainScratchBuffer) > 0)
		{
			VAD.ProcessSamples(DrainScratchBuffer);
		}

		const EVoiceVADState CurrentVAD = VAD.GetState();
		if (CurrentVAD != LastBroadcastVADState)
		{
			LastBroadcastVADState = CurrentVAD;
			OnVADStateChanged.Broadcast(CurrentVAD);
		}

		ActiveChantElapsedSeconds += DeltaTime;

		if (bPendingReleaseTailFlush)
		{
			ReleaseTailRemainingSeconds -= DeltaTime;
			if (ReleaseTailRemainingSeconds <= 0.0f)
			{
				CompleteStopListening(true);
				return;
			}
		}
		else
		{
			InferenceStepAccumulator += DeltaTime;

			if (CurrentVAD == EVoiceVADState::Speech)
			{
				bDispatchedHangoverPartial = false;
				const float StepInterval = FMath::Max(0.10f, ActiveSession.InferenceStepSeconds);
				if (InferenceStepAccumulator >= StepInterval && VAD.HasActiveUtterance(0.25f))
				{
					InferenceStepAccumulator = 0.0f;
					bDispatchedAnySinceSpeechOnset = true;
					DispatchWindow(false);
				}
			}
			else if (CurrentVAD == EVoiceVADState::Hangover)
			{
				if (!bDispatchedHangoverPartial && VAD.HasActiveUtterance(0.25f))
				{
					bDispatchedHangoverPartial = true;
					InferenceStepAccumulator = 0.0f;
					bDispatchedAnySinceSpeechOnset = true;
					DispatchWindow(false);
				}
			}
			else
			{
				bDispatchedHangoverPartial = false;
			}

			if (ActiveSession.ActivationMode == EVoiceActivationMode::ToggleToChant)
			{
				if (VAD.ConsumeSpeechEndedFlag())
				{
					StopListening(true);
				}
				else if (ActiveChantElapsedSeconds >= ActiveVADConfig.MaxUtteranceSeconds)
				{
					StopListening(true);
				}
			}
		}
	}

	if (bDebugOverlayEnabled)
	{
		DrawDebugOverlay();
	}
}

IVoiceRecognizerBackend* UVoiceRecognizerSubsystem::GetActiveBackend() const
{
	return LocalBackend.Get();
}

void UVoiceRecognizerSubsystem::InitializeBackend(const FString& ModelFileNameOrPath)
{
	if (LocalBackend.IsValid())
	{
		LocalBackend->InitializeAsync(ModelFileNameOrPath);
	}
}

void UVoiceRecognizerSubsystem::SetPerformanceTier(EVoicePerformanceTier NewTier)
{
	ActivePerformanceTier = NewTier;
	SavePerformanceTier(NewTier);

	SavedSelectedModelOverride.Reset();
	SavedUseGpuOverride = INDEX_NONE;
	SaveModelAndGpuOverrides();

	FString TargetModel;
	bool bTargetGpu = false;
	ResolveEffectiveBackendSettings(TargetModel, bTargetGpu);

	if (LocalBackend.IsValid())
	{
		LocalBackend->SetUseGpu(bTargetGpu);
		LocalBackend->InitializeAsync(TargetModel);
	}

	UE_LOG(
		LogScrubbyVoiceCasting,
		Log,
		TEXT("PerformanceTier set to %s -> Model='%s', GPU=%s."),
		LexToString(NewTier),
		*TargetModel,
		bTargetGpu ? TEXT("Requested") : TEXT("CPU"));
}

bool UVoiceRecognizerSubsystem::IsGpuAccelerationAvailable() const
{
	return LocalBackend.IsValid() && LocalBackend->HasGpuSupport();
}

TArray<FString> UVoiceRecognizerSubsystem::GetAvailableVoiceModels() const
{
	TArray<FString> FoundModels;
	const FString ModelsDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ScrubbyBoo"), TEXT("VoiceCasting"), TEXT("Models"));
	IFileManager::Get().FindFiles(FoundModels, *(ModelsDir / TEXT("*.bin")), true, false);
	FoundModels.Sort();
	return FoundModels;
}

void UVoiceRecognizerSubsystem::SetSelectedVoiceModel(const FString& ModelFileName)
{
	const FString Trimmed = ModelFileName.TrimStartAndEnd();
	SavedSelectedModelOverride = Trimmed.IsEmpty() ? FString() : FPaths::GetCleanFilename(Trimmed);
	SaveModelAndGpuOverrides();

	FString TargetModel;
	bool bTargetGpu = false;
	ResolveEffectiveBackendSettings(TargetModel, bTargetGpu);

	if (LocalBackend.IsValid())
	{
		LocalBackend->SetUseGpu(bTargetGpu);
		LocalBackend->InitializeAsync(TargetModel);
	}

	UE_LOG(
		LogScrubbyVoiceCasting,
		Log,
		TEXT("SelectedVoiceModel set to '%s' (override='%s', GPU=%s)."),
		*TargetModel,
		*SavedSelectedModelOverride,
		bTargetGpu ? TEXT("Requested") : TEXT("CPU"));
}

FString UVoiceRecognizerSubsystem::GetSelectedVoiceModel() const
{
	FString EffectiveModel;
	bool bEffectiveGpu = false;
	ResolveEffectiveBackendSettings(EffectiveModel, bEffectiveGpu);
	return EffectiveModel;
}

void UVoiceRecognizerSubsystem::SetUseGpuAcceleration(bool bEnable)
{
	SavedUseGpuOverride = bEnable ? 1 : 0;
	SaveModelAndGpuOverrides();

	FString TargetModel;
	bool bTargetGpu = false;
	ResolveEffectiveBackendSettings(TargetModel, bTargetGpu);

	if (LocalBackend.IsValid())
	{
		LocalBackend->SetUseGpu(bTargetGpu);
		LocalBackend->InitializeAsync(TargetModel);
	}

	UE_LOG(
		LogScrubbyVoiceCasting,
		Log,
		TEXT("UseGpuAcceleration override set to %s -> EffectiveGPU=%s (Supported=%s), Model='%s'."),
		bEnable ? TEXT("ON") : TEXT("OFF"),
		bTargetGpu ? TEXT("Requested") : TEXT("CPU"),
		IsGpuAccelerationAvailable() ? TEXT("Yes") : TEXT("No"),
		*TargetModel);
}

bool UVoiceRecognizerSubsystem::GetUseGpuAcceleration() const
{
	FString EffectiveModel;
	bool bEffectiveGpu = false;
	ResolveEffectiveBackendSettings(EffectiveModel, bEffectiveGpu);
	return bEffectiveGpu && IsGpuAccelerationAvailable();
}

void UVoiceRecognizerSubsystem::SetStreamerSafeSubtitlesEnabled(bool bEnabled)
{
	if (bStreamerSafeSubtitles == bEnabled)
	{
		return;
	}

	bStreamerSafeSubtitles = bEnabled;
	SaveStreamerSafeMode();
	OnStreamerSafeModeChanged.Broadcast(bStreamerSafeSubtitles);
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Streamer Safe Subtitles %s."), bStreamerSafeSubtitles ? TEXT("ENABLED") : TEXT("DISABLED"));
}

void UVoiceRecognizerSubsystem::LoadStreamerSafeMode()
{
	bStreamerSafeSubtitles = false;
	if (!GConfig)
	{
		return;
	}

	GConfig->GetBool(TEXT("ScrubbyBoo.VoiceCasting"), TEXT("StreamerSafeSubtitles"), bStreamerSafeSubtitles, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::SaveStreamerSafeMode()
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetBool(TEXT("ScrubbyBoo.VoiceCasting"), TEXT("StreamerSafeSubtitles"), bStreamerSafeSubtitles, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::LoadSavedPerformanceTier()
{
	ActivePerformanceTier = EVoicePerformanceTier::Auto;
	if (!GConfig)
	{
		return;
	}

	FString TierStr;
	if (GConfig->GetString(TEXT("VoiceCasting"), TEXT("PerformanceTier"), TierStr, GGameUserSettingsIni))
	{
		if (TierStr.Equals(TEXT("HighGPU"), ESearchCase::IgnoreCase) || TierStr.Equals(TEXT("High"), ESearchCase::IgnoreCase))
		{
			ActivePerformanceTier = EVoicePerformanceTier::HighQualityGPU;
		}
		else if (TierStr.Equals(TEXT("BalancedCPU"), ESearchCase::IgnoreCase) || TierStr.Equals(TEXT("Balanced"), ESearchCase::IgnoreCase))
		{
			ActivePerformanceTier = EVoicePerformanceTier::BalancedCPU;
		}
		else if (TierStr.Equals(TEXT("FastCPU"), ESearchCase::IgnoreCase) || TierStr.Equals(TEXT("Fast"), ESearchCase::IgnoreCase))
		{
			ActivePerformanceTier = EVoicePerformanceTier::FastCPU;
		}
	}
}

void UVoiceRecognizerSubsystem::SavePerformanceTier(EVoicePerformanceTier Tier)
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetString(TEXT("VoiceCasting"), TEXT("PerformanceTier"), LexToString(Tier), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::ResolveTierSettings(EVoicePerformanceTier Tier, FString& OutModelFile, bool& OutUseGpu) const
{
	const bool bHasGpu = IsGpuAccelerationAvailable();

	switch (Tier)
	{
	case EVoicePerformanceTier::HighQualityGPU:
		OutUseGpu = bHasGpu;
		OutModelFile = TEXT("ggml-small-q5_1.bin");
		break;

	case EVoicePerformanceTier::BalancedCPU:
		OutUseGpu = false;
		OutModelFile = TEXT("ggml-base-q5_1.bin");
		break;

	case EVoicePerformanceTier::FastCPU:
		OutUseGpu = false;
		OutModelFile = TEXT("ggml-tiny-q5_1.bin");
		break;

	case EVoicePerformanceTier::Auto:
	default:
		if (bHasGpu)
		{
			OutUseGpu = true;
			OutModelFile = TEXT("ggml-small-q5_1.bin");
		}
		else
		{
			OutUseGpu = false;
			const FString BasePath = FWhisperLocalBackend::ResolveModelPath(TEXT("ggml-base-q5_1.bin"));
			OutModelFile = FPaths::FileExists(BasePath) ? TEXT("ggml-base-q5_1.bin") : TEXT("ggml-small-q5_1.bin");
		}
		break;
	}
}

void UVoiceRecognizerSubsystem::LoadSavedModelAndGpuOverrides()
{
	SavedSelectedModelOverride.Reset();
	SavedUseGpuOverride = INDEX_NONE;
	if (!GConfig)
	{
		return;
	}

	FString LoadedModel;
	if (GConfig->GetString(TEXT("VoiceCasting"), TEXT("SelectedModel"), LoadedModel, GGameUserSettingsIni))
	{
		LoadedModel = LoadedModel.TrimStartAndEnd();
		if (!LoadedModel.IsEmpty())
		{
			SavedSelectedModelOverride = FPaths::GetCleanFilename(LoadedModel);
		}
	}

	int32 LoadedGpuOverride = INDEX_NONE;
	if (GConfig->GetInt(TEXT("VoiceCasting"), TEXT("UseGpuOverride"), LoadedGpuOverride, GGameUserSettingsIni))
	{
		if (LoadedGpuOverride == 0 || LoadedGpuOverride == 1)
		{
			SavedUseGpuOverride = LoadedGpuOverride;
		}
	}
}

void UVoiceRecognizerSubsystem::SaveModelAndGpuOverrides()
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetString(TEXT("VoiceCasting"), TEXT("SelectedModel"), *SavedSelectedModelOverride, GGameUserSettingsIni);
	GConfig->SetInt(TEXT("VoiceCasting"), TEXT("UseGpuOverride"), SavedUseGpuOverride, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::ResolveEffectiveBackendSettings(FString& OutModelFile, bool& OutUseGpu) const
{
	ResolveTierSettings(ActivePerformanceTier, OutModelFile, OutUseGpu);

	if (!SavedSelectedModelOverride.IsEmpty())
	{
		OutModelFile = SavedSelectedModelOverride;
	}

	if (SavedUseGpuOverride != INDEX_NONE)
	{
		OutUseGpu = (SavedUseGpuOverride != 0) && IsGpuAccelerationAvailable();
	}
}

TArray<FVoiceCaptureDeviceEntry> UVoiceRecognizerSubsystem::GetAvailableInputDevices()
{
	TArray<FVoiceCaptureDeviceEntry> Devices;
	AudioCapture.GetAvailableDevices(Devices);
	return Devices;
}

void UVoiceRecognizerSubsystem::SetInputDeviceIndex(int32 DeviceIndex)
{
	if (DeviceIndex < 0)
	{
		ApplyInputDeviceSelection(INDEX_NONE, TEXT(""), TEXT("OS Default"), true);
		return;
	}

	const TArray<FVoiceCaptureDeviceEntry> Devices = GetAvailableInputDevices();
	if (!Devices.IsValidIndex(DeviceIndex))
	{
		UE_LOG(
			LogScrubbyVoiceCasting,
			Warning,
			TEXT("SetInputDeviceIndex(%d) ignored: valid range is -1 (OS Default) or 0..%d."),
			DeviceIndex,
			Devices.Num() - 1);
		return;
	}

	const FVoiceCaptureDeviceEntry& Chosen = Devices[DeviceIndex];
	ApplyInputDeviceSelection(DeviceIndex, Chosen.DeviceId, Chosen.DeviceName, true);
}

bool UVoiceRecognizerSubsystem::SetInputDeviceById(const FString& DeviceId, const FString& FallbackDeviceName)
{
	if (DeviceId.IsEmpty() && FallbackDeviceName.IsEmpty())
	{
		return ApplyInputDeviceSelection(INDEX_NONE, TEXT(""), TEXT("OS Default"), true);
	}

	FString ResolvedId;
	FString ResolvedName;
	const int32 FoundIndex = ResolveDeviceIndexByIdOrName(DeviceId, FallbackDeviceName, ResolvedId, ResolvedName);
	if (FoundIndex == INDEX_NONE)
	{
		UE_LOG(
			LogScrubbyVoiceCasting,
			Warning,
			TEXT("Saved/requested mic '%s' (%s) not currently connected; falling back to OS Default."),
			*FallbackDeviceName,
			*DeviceId);
		// Keep saved preference intact so it auto-reconnects when plugged back in.
		ApplyInputDeviceSelection(INDEX_NONE, SavedInputDeviceId, SavedInputDeviceName, false);
		return false;
	}

	return ApplyInputDeviceSelection(FoundIndex, ResolvedId, ResolvedName, true);
}

FString UVoiceRecognizerSubsystem::GetActiveInputDeviceName() const
{
	if (AudioCapture.IsCapturing())
	{
		const FString ActiveName = AudioCapture.GetActiveDeviceName();
		if (!ActiveName.IsEmpty())
		{
			return ActiveName;
		}
	}

	if (SelectedInputDeviceIndex != INDEX_NONE && !SavedInputDeviceName.IsEmpty())
	{
		return SavedInputDeviceName;
	}

	return TEXT("OS Default");
}

void UVoiceRecognizerSubsystem::LoadSavedInputDevicePreference()
{
	if (!GConfig)
	{
		return;
	}

	FString ConfigId;
	FString ConfigName;
	GConfig->GetString(TEXT("VoiceCasting"), TEXT("InputDeviceId"), ConfigId, GGameUserSettingsIni);
	GConfig->GetString(TEXT("VoiceCasting"), TEXT("InputDeviceName"), ConfigName, GGameUserSettingsIni);

	SavedInputDeviceId = ConfigId;
	SavedInputDeviceName = ConfigName;

	if (ConfigId.IsEmpty() && ConfigName.IsEmpty())
	{
		SelectedInputDeviceIndex = INDEX_NONE;
		return;
	}

	FString ResolvedId;
	FString ResolvedName;
	const int32 FoundIndex = ResolveDeviceIndexByIdOrName(ConfigId, ConfigName, ResolvedId, ResolvedName);
	if (FoundIndex != INDEX_NONE)
	{
		SelectedInputDeviceIndex = FoundIndex;
		SavedInputDeviceId = ResolvedId;
		SavedInputDeviceName = ResolvedName;
		UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Restored preferred mic [%d] '%s'."), FoundIndex, *ResolvedName);
	}
	else
	{
		SelectedInputDeviceIndex = INDEX_NONE;
		UE_LOG(
			LogScrubbyVoiceCasting,
			Warning,
			TEXT("Saved mic '%s' not found at startup; using OS Default until reconnected."),
			*ConfigName);
	}
}

void UVoiceRecognizerSubsystem::SaveInputDevicePreference(const FString& DeviceId, const FString& DeviceName)
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetString(TEXT("VoiceCasting"), TEXT("InputDeviceId"), *DeviceId, GGameUserSettingsIni);
	GConfig->SetString(TEXT("VoiceCasting"), TEXT("InputDeviceName"), *DeviceName, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

int32 UVoiceRecognizerSubsystem::ResolveDeviceIndexByIdOrName(
	const FString& DeviceId,
	const FString& FallbackName,
	FString& OutResolvedId,
	FString& OutResolvedName)
{
	const TArray<FVoiceCaptureDeviceEntry> Devices = GetAvailableInputDevices();

	if (!DeviceId.IsEmpty())
	{
		for (const FVoiceCaptureDeviceEntry& Dev : Devices)
		{
			if (Dev.DeviceId == DeviceId)
			{
				OutResolvedId = Dev.DeviceId;
				OutResolvedName = Dev.DeviceName;
				return Dev.DeviceIndex;
			}
		}
	}

	if (!FallbackName.IsEmpty())
	{
		for (const FVoiceCaptureDeviceEntry& Dev : Devices)
		{
			if (Dev.DeviceName.Equals(FallbackName, ESearchCase::IgnoreCase))
			{
				OutResolvedId = Dev.DeviceId;
				OutResolvedName = Dev.DeviceName;
				return Dev.DeviceIndex;
			}
		}
	}

	return INDEX_NONE;
}

bool UVoiceRecognizerSubsystem::ApplyInputDeviceSelection(
	int32 DeviceIndex,
	const FString& DeviceId,
	const FString& DeviceName,
	bool bPersistPreference)
{
	SelectedInputDeviceIndex = DeviceIndex;
	if (bPersistPreference)
	{
		SavedInputDeviceId = DeviceId;
		SavedInputDeviceName = DeviceName;
		SaveInputDevicePreference(DeviceId, DeviceName);
	}

	if (!IsRunningDedicatedServer())
	{
		AudioCapture.SwitchDeviceAsync(SelectedInputDeviceIndex);
	}

	if (bIsListening)
	{
		AudioCapture.SetAcceptAudio(!bCaptureOnlyWhenViewportFocused || IsGameViewportFocused());
		AudioCapture.ClearBufferedSamples();
		VAD.ResetUtterance();
		InferenceStepAccumulator = 0.0f;
	}

	const FString ActiveName = GetActiveInputDeviceName();
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Active mic set to [%d] '%s'."), SelectedInputDeviceIndex, *ActiveName);
	OnInputDeviceChanged.Broadcast(SelectedInputDeviceIndex, ActiveName);
	return true;
}

void UVoiceRecognizerSubsystem::ConfigureVAD(const FVoiceVADConfig& NewConfig)
{
	ActiveVADConfig = NewConfig;
	VAD.Configure(ActiveVADConfig);
}

bool UVoiceRecognizerSubsystem::StartListening(const FString& LanguageCode, const FString& InitialPrompt, EVoiceActivationMode ActivationMode)
{
	if (bIsListening)
	{
		CompleteStopListening(false);
	}

	bPendingReleaseTailFlush = false;
	ReleaseTailRemainingSeconds = 0.0f;

	ActiveSession.SessionId = NextSessionId++;
	ActiveSession.LanguageCode = LanguageCode.IsEmpty() ? TEXT("en") : LanguageCode.ToLower();
	ActiveSession.InitialPrompt = InitialPrompt;
	ActiveSession.ActivationMode = ActivationMode;

	NextSequenceNumber = 1;
	InferenceStepAccumulator = 0.0f;
	ActiveChantElapsedSeconds = 0.0f;
	bDispatchedAnySinceSpeechOnset = false;
	bDispatchedHangoverPartial = false;
	LastBroadcastVADState = EVoiceVADState::Silence;

	VAD.ResetUtterance();
	AudioCapture.ClearBufferedSamples();
	AudioCapture.SetAcceptAudio(!bCaptureOnlyWhenViewportFocused || IsGameViewportFocused());

	if (!IsRunningDedicatedServer())
	{
		AudioCapture.EnsureStreamOpenAsync(SelectedInputDeviceIndex);
	}

	if (IVoiceRecognizerBackend* Active = GetActiveBackend())
	{
		Active->StartSession(ActiveSession);
	}

	bIsListening = true;
	UE_LOG(
		LogScrubbyVoiceCasting,
		Log,
		TEXT("VoiceCasting listening started (Session=%d, Lang='%s', Mode=%s)."),
		ActiveSession.SessionId,
		*ActiveSession.LanguageCode,
		ActivationMode == EVoiceActivationMode::PushToChant ? TEXT("PushToChant") : TEXT("ToggleToChant"));

	return true;
}

void UVoiceRecognizerSubsystem::StopListening(bool bFlushFinal)
{
	if (!bIsListening)
	{
		return;
	}

	// Keep Push-to-Chant capture alive briefly after key release so WASAPI buffer lag never clips final syllables.
	if (bFlushFinal && ActiveSession.ActivationMode == EVoiceActivationMode::PushToChant)
	{
		if (!bPendingReleaseTailFlush)
		{
			bPendingReleaseTailFlush = true;
			ReleaseTailRemainingSeconds = PushToChantReleaseTailSeconds;
		}
		return;
	}

	CompleteStopListening(bFlushFinal);
}

void UVoiceRecognizerSubsystem::CompleteStopListening(bool bFlushFinal)
{
	bPendingReleaseTailFlush = false;
	ReleaseTailRemainingSeconds = 0.0f;

	if (!bIsListening)
	{
		return;
	}

	// Drain final buffered samples into VAD, then gate off the warm capture stream without closing WASAPI.
	DrainScratchBuffer.Reset();
	if (AudioCapture.DrainSamples16k(DrainScratchBuffer) > 0)
	{
		VAD.ProcessSamples(DrainScratchBuffer);
	}

	AudioCapture.SetAcceptAudio(false);
	AudioCapture.ClearBufferedSamples();
	bIsListening = false;
	bDispatchedAnySinceSpeechOnset = false;
	bDispatchedHangoverPartial = false;

	if (bFlushFinal)
	{
		if (VAD.HasActiveUtterance(0.15f) && IsBackendReady())
		{
			DispatchWindow(true);
		}
		else
		{
			if (IVoiceRecognizerBackend* Active = GetActiveBackend())
			{
				Active->CancelSession(ActiveSession.SessionId);
			}

			// Immediately notify listeners that the flush finished with no speech instead of waiting for timeout.
			FVoiceTranscriptPacket EmptyFinalPacket;
			EmptyFinalPacket.SessionId = ActiveSession.SessionId;
			EmptyFinalPacket.SequenceNumber = NextSequenceNumber++;
			EmptyFinalPacket.LanguageCode = ActiveSession.LanguageCode;
			EmptyFinalPacket.NoSpeechProb = 1.0f;
			EmptyFinalPacket.bIsFinal = true;
			EmptyFinalPacket.bRejectedAsSilence = true;
			EmptyFinalPacket.InferenceMs = 0.0f;
			HandleBackendTranscript(EmptyFinalPacket);
		}
	}
	else
	{
		if (IVoiceRecognizerBackend* Active = GetActiveBackend())
		{
			Active->CancelSession(ActiveSession.SessionId);
		}
	}

	if (LastBroadcastVADState != EVoiceVADState::Silence)
	{
		LastBroadcastVADState = EVoiceVADState::Silence;
		OnVADStateChanged.Broadcast(EVoiceVADState::Silence);
	}
}

void UVoiceRecognizerSubsystem::CancelListening()
{
	bDispatchedAnySinceSpeechOnset = false;
	bDispatchedHangoverPartial = false;
	StopListening(false);
	VAD.ResetUtterance();
}

void UVoiceRecognizerSubsystem::SetSessionPromptHint(const FString& InitialPrompt)
{
	ActiveSession.InitialPrompt = InitialPrompt;
	if (bIsListening)
	{
		if (IVoiceRecognizerBackend* Active = GetActiveBackend())
		{
			Active->StartSession(ActiveSession);
		}
	}
}

void UVoiceRecognizerSubsystem::SetCaptureOnlyWhenViewportFocused(bool bEnable)
{
	bCaptureOnlyWhenViewportFocused = bEnable;
}

void UVoiceRecognizerSubsystem::SetDebugOverlayEnabled(bool bEnabled)
{
	bDebugOverlayEnabled = bEnabled;
	if (!bEnabled && GEngine)
	{
		for (int32 Key = 840100; Key <= 840107; ++Key)
		{
			GEngine->RemoveOnScreenDebugMessage(Key);
		}
	}
}

void UVoiceRecognizerSubsystem::SetMicTestMeteringEnabled(bool bEnabled)
{
	bMicTestMeteringEnabled = bEnabled;
	AudioCapture.SetMeteringEnabled(bEnabled);

	if (bEnabled && !IsRunningDedicatedServer() && !AudioCapture.IsCapturing() && !AudioCapture.IsOpening())
	{
		AudioCapture.EnsureStreamOpenAsync(SelectedInputDeviceIndex);
	}
}

bool UVoiceRecognizerSubsystem::IsBackendReady() const
{
	const IVoiceRecognizerBackend* Active = GetActiveBackend();
	return Active != nullptr && Active->IsReady();
}

float UVoiceRecognizerSubsystem::GetCurrentMicLevelNormalized() const
{
	return (bIsListening || bMicTestMeteringEnabled) ? AudioCapture.GetCurrentNormalizedLevel() : 0.0f;
}

float UVoiceRecognizerSubsystem::GetCurrentMicDb() const
{
	return (bIsListening || bMicTestMeteringEnabled) ? AudioCapture.GetCurrentMicDb() : -96.0f;
}

FVoiceBackendMetrics UVoiceRecognizerSubsystem::GetBackendMetrics() const
{
	if (const IVoiceRecognizerBackend* Active = GetActiveBackend())
	{
		FVoiceBackendMetrics Metrics = Active->GetMetrics();
		Metrics.PerformanceTier = ActivePerformanceTier;
		return Metrics;
	}
	return FVoiceBackendMetrics();
}

void UVoiceRecognizerSubsystem::DispatchWindow(bool bIsFinal)
{
	IVoiceRecognizerBackend* Active = GetActiveBackend();
	if (!Active || !Active->IsReady())
	{
		return;
	}

	WindowScratchBuffer.Reset();
	if (bIsFinal)
	{
		VAD.GetFullUtterance(WindowScratchBuffer);
	}
	else
	{
		VAD.GetSlidingWindow(ActiveSession.SlidingWindowSeconds, WindowScratchBuffer);
	}

	if (WindowScratchBuffer.Num() > 0)
	{
		TArray<float> AudioCopy = WindowScratchBuffer;
		NormalizeAndPadAudioForWhisper(AudioCopy);
		Active->SubmitAudioWindow(MoveTemp(AudioCopy), bIsFinal, ActiveSession.SessionId, NextSequenceNumber++);
	}
}

void UVoiceRecognizerSubsystem::NormalizeAndPadAudioForWhisper(TArray<float>& InOutPcm16k)
{
	if (InOutPcm16k.Num() == 0)
	{
		return;
	}

	// 1. Utterance peak normalization (AGC) so quiet speech and loud shouts hit a consistent level.
	float Peak = 0.0f;
	for (const float Sample : InOutPcm16k)
	{
		Peak = FMath::Max(Peak, FMath::Abs(Sample));
	}
	if (Peak >= 0.015f)
	{
		const float Gain = FMath::Clamp(0.85f / Peak, 0.5f, 6.0f);
		for (float& Sample : InOutPcm16k)
		{
			Sample = FMath::Clamp(Sample * Gain, -0.98f, 0.98f);
		}
	}

	// 2. Pad with 250 ms lead silence + 350 ms tail silence (minimum 1.2s total) to prevent edge truncation.
	constexpr int32 LeadSilenceSamples = 4000;   // 250 ms @ 16 kHz
	constexpr int32 TailSilenceSamples = 5600;   // 350 ms @ 16 kHz
	constexpr int32 MinTotalSamples = 19200;     // 1.2 s  @ 16 kHz

	const int32 BaseTotal = LeadSilenceSamples + InOutPcm16k.Num() + TailSilenceSamples;
	const int32 FinalTotal = FMath::Max(BaseTotal, MinTotalSamples);
	const int32 EffectiveTail = FinalTotal - LeadSilenceSamples - InOutPcm16k.Num();

	TArray<float> Padded;
	Padded.SetNumZeroed(FinalTotal);
	FMemory::Memcpy(Padded.GetData() + LeadSilenceSamples, InOutPcm16k.GetData(), InOutPcm16k.Num() * sizeof(float));
	check(EffectiveTail >= TailSilenceSamples);
	InOutPcm16k = MoveTemp(Padded);
}

void UVoiceRecognizerSubsystem::HandleBackendTranscript(const FVoiceTranscriptPacket& Packet)
{
	FVoiceTranscriptPacket EffectivePacket = Packet;
	if (!EffectivePacket.bRejectedAsSilence && !EffectivePacket.RawText.IsEmpty()
		&& FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(EffectivePacket.RawText))
	{
		UE_LOG(
			LogScrubbyVoiceCasting,
			Warning,
			TEXT("Rejected degenerate Whisper repetition hallucination (%d chars): '%s'"),
			EffectivePacket.RawText.Len(),
			*EffectivePacket.RawText.Left(32));
		EffectivePacket.RawText.Reset();
		EffectivePacket.bRejectedAsSilence = true;
	}

	if (!EffectivePacket.bRejectedAsSilence && !EffectivePacket.RawText.IsEmpty())
	{
		LastTranscript = EffectivePacket;
		UE_LOG(
			LogScrubbyVoiceCasting,
			Log,
			TEXT("[%s | %s | %.0f ms | NoSpeech=%.2f] %s"),
			*EffectivePacket.LanguageCode,
			EffectivePacket.bIsFinal ? TEXT("FINAL") : TEXT("PARTIAL"),
			EffectivePacket.InferenceMs,
			EffectivePacket.NoSpeechProb,
			*EffectivePacket.RawText);

		if (bHasActiveTestChant && !ActiveTestTracker.IsTerminated())
		{
			TArray<FVoiceChantTrackerEvent> Events;
			ActiveTestTracker.ProcessTranscript(EffectivePacket.RawText, EffectivePacket.bIsFinal, Events);
			for (const FVoiceChantTrackerEvent& Ev : Events)
			{
				UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("  [TestChant Event=%d] Token='%s' Sim=%.2f Power=%.2fx Fails=%d"),
					static_cast<int32>(Ev.EventType), *Ev.TokenText, Ev.Similarity, Ev.CurrentSpellPower, Ev.TotalFailures);
			}
		}
	}

	OnTranscriptReceived.Broadcast(EffectivePacket);
}

void UVoiceRecognizerSubsystem::Debug_StartTestChant(const FString& LanguageCode, const FString& Incantation, const FString& OptionalReadingHint)
{
	ActiveTestChantRaw = Incantation;
	bHasActiveTestChant = true;
	ActiveTestTracker.StartChant(Incantation, LanguageCode, FVoiceChantMatchConfig(), OptionalReadingHint);
	SetSessionPromptHint(Incantation);
	SetDebugOverlayEnabled(true);

	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[TestChant] Started (%s): %s"),
		*LanguageCode, *ActiveTestTracker.FormatDebugStatusString());
}

void UVoiceRecognizerSubsystem::Debug_InjectMockTranscript(const FString& MockText, bool bIsFinal)
{
	FVoiceTranscriptPacket MockPacket;
	MockPacket.SessionId = ActiveSession.SessionId;
	MockPacket.SequenceNumber = NextSequenceNumber++;
	MockPacket.RawText = MockText;
	MockPacket.LanguageCode = ActiveSession.LanguageCode.IsEmpty() ? TEXT("en") : ActiveSession.LanguageCode;
	MockPacket.AvgLogProb = -0.15f;
	MockPacket.NoSpeechProb = 0.01f;
	MockPacket.bIsFinal = bIsFinal;
	MockPacket.bRejectedAsSilence = false;
	MockPacket.InferenceMs = 0.0f;

	HandleBackendTranscript(MockPacket);
}

void UVoiceRecognizerSubsystem::SaveCustomIncantationEntry(const FVoiceCustomIncantationEntry& Entry)
{
	if (Entry.SpellId.IsNone() || Entry.CustomText.IsEmpty())
	{
		return;
	}

	bool bReplaced = false;
	for (FVoiceCustomIncantationEntry& Existing : SavedCustomIncantations)
	{
		if (Existing.SpellId == Entry.SpellId && Existing.LanguageCode == Entry.LanguageCode)
		{
			Existing = Entry;
			bReplaced = true;
			break;
		}
	}
	if (!bReplaced)
	{
		SavedCustomIncantations.Add(Entry);
	}

	PersistCustomIncantations();
}

void UVoiceRecognizerSubsystem::ClearSavedCustomIncantations()
{
	SavedCustomIncantations.Reset();
	PersistCustomIncantations();
}

void UVoiceRecognizerSubsystem::LoadSavedCustomIncantations()
{
	SavedCustomIncantations.Reset();
	if (!GConfig)
	{
		return;
	}

	TArray<FString> RawEntries;
	GConfig->GetArray(TEXT("VoiceCasting.CustomIncantations"), TEXT("Entries"), RawEntries, GGameUserSettingsIni);

	bool bPurgedPoisonedReading = false;
	for (const FString& Line : RawEntries)
	{
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT("|"), false);
		if (Parts.Num() < 4)
		{
			continue;
		}

		TArray<uint8> TextBytes;
		TArray<uint8> ReadingBytes;
		if (!FBase64::Decode(Parts[2], TextBytes))
		{
			continue;
		}
		if (!Parts[3].IsEmpty())
		{
			FBase64::Decode(Parts[3], ReadingBytes);
		}

		FVoiceCustomIncantationEntry Entry;
		Entry.SpellId = FName(*Parts[0]);
		Entry.LanguageCode = FName(*Parts[1]);
		Entry.CustomText = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(TextBytes.GetData()), TextBytes.Num()));
		if (ReadingBytes.Num() > 0)
		{
			Entry.ReadingHint = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(ReadingBytes.GetData()), ReadingBytes.Num()));
			if (FVoiceTextNormalizer::IsDegenerateRepetitionHallucination(Entry.ReadingHint))
			{
				UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Cleared poisoned repetition ReadingHint for '%s' (%s)."),
					*Entry.SpellId.ToString(), *Entry.LanguageCode.ToString());
				Entry.ReadingHint.Reset();
				bPurgedPoisonedReading = true;
			}
		}

		if (!Entry.SpellId.IsNone() && !Entry.CustomText.IsEmpty())
		{
			SavedCustomIncantations.Add(MoveTemp(Entry));
		}
	}

	if (bPurgedPoisonedReading)
	{
		PersistCustomIncantations();
	}

	if (SavedCustomIncantations.Num() > 0)
	{
		UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Loaded %d persisted custom incantation(s) from GameUserSettings.ini."), SavedCustomIncantations.Num());
	}
}

void UVoiceRecognizerSubsystem::PersistCustomIncantations()
{
	if (!GConfig)
	{
		return;
	}

	TArray<FString> RawEntries;
	RawEntries.Reserve(SavedCustomIncantations.Num());

	for (const FVoiceCustomIncantationEntry& Entry : SavedCustomIncantations)
	{
		FTCHARToUTF8 TextUtf8(*Entry.CustomText);
		const FString TextB64 = FBase64::Encode(reinterpret_cast<const uint8*>(TextUtf8.Get()), TextUtf8.Length());

		FString ReadingB64;
		if (!Entry.ReadingHint.IsEmpty())
		{
			FTCHARToUTF8 ReadingUtf8(*Entry.ReadingHint);
			ReadingB64 = FBase64::Encode(reinterpret_cast<const uint8*>(ReadingUtf8.Get()), ReadingUtf8.Length());
		}

		RawEntries.Add(FString::Printf(TEXT("%s|%s|%s|%s"),
			*Entry.SpellId.ToString(),
			*Entry.LanguageCode.ToString(),
			*TextB64,
			*ReadingB64));
	}

	GConfig->SetArray(TEXT("VoiceCasting.CustomIncantations"), TEXT("Entries"), RawEntries, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::LoadSavedEquippedSpells()
{
	SavedEquippedSpellIds.Reset();
	SavedActiveSpellSlotIndex = 0;
	if (!GConfig)
	{
		return;
	}

	FString RawEquipped;
	if (GConfig->GetString(TEXT("VoiceCasting"), TEXT("EquippedSpells"), RawEquipped, GGameUserSettingsIni))
	{
		TArray<FString> Parts;
		RawEquipped.ParseIntoArray(Parts, TEXT(","), true);
		for (FString& Part : Parts)
		{
			Part = Part.TrimStartAndEnd();
			if (!Part.IsEmpty())
			{
				const FName SpellId(*Part);
				if (!SpellId.IsNone())
				{
					SavedEquippedSpellIds.AddUnique(SpellId);
				}
			}
		}
	}

	int32 LoadedSlot = 0;
	if (GConfig->GetInt(TEXT("VoiceCasting"), TEXT("ActiveSpellSlot"), LoadedSlot, GGameUserSettingsIni))
	{
		SavedActiveSpellSlotIndex = FMath::Max(0, LoadedSlot);
	}
}

void UVoiceRecognizerSubsystem::SaveEquippedSpells(const TArray<FName>& SpellIds, int32 ActiveSlotIndex)
{
	SavedEquippedSpellIds.Reset();
	for (const FName& Id : SpellIds)
	{
		if (!Id.IsNone())
		{
			SavedEquippedSpellIds.AddUnique(Id);
		}
	}
	SavedActiveSpellSlotIndex = SavedEquippedSpellIds.Num() > 0
		? FMath::Clamp(ActiveSlotIndex, 0, SavedEquippedSpellIds.Num() - 1)
		: 0;

	if (!GConfig)
	{
		return;
	}

	TArray<FString> Parts;
	Parts.Reserve(SavedEquippedSpellIds.Num());
	for (const FName& Id : SavedEquippedSpellIds)
	{
		Parts.Add(Id.ToString());
	}

	GConfig->SetString(TEXT("VoiceCasting"), TEXT("EquippedSpells"), *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
	GConfig->SetInt(TEXT("VoiceCasting"), TEXT("ActiveSpellSlot"), SavedActiveSpellSlotIndex, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

TArray<FString> UVoiceRecognizerSubsystem::GetSupportedLanguageLabels()
{
	return {
		TEXT("English"),
		TEXT("\u0E44\u0E17\u0E22 (Thai)"),
		TEXT("\u65E5\u672C\u8A9E (Japanese)")
	};
}

FName UVoiceRecognizerSubsystem::LanguageLabelToCode(const FString& DisplayLabel)
{
	const FString Clean = DisplayLabel.TrimStartAndEnd().ToLower();
	if (Clean.Equals(TEXT("th")) || Clean.Contains(TEXT("thai")) || Clean.Contains(TEXT("\u0E44\u0E17\u0E22")))
	{
		return FName(TEXT("th"));
	}
	if (Clean.Equals(TEXT("ja")) || Clean.Equals(TEXT("jp")) || Clean.Contains(TEXT("japanese")) || Clean.Contains(TEXT("\u65E5\u672C\u8A9E")))
	{
		return FName(TEXT("ja"));
	}
	return FName(TEXT("en"));
}

FString UVoiceRecognizerSubsystem::LanguageCodeToLabel(FName LanguageCode)
{
	const FName Normalized = LanguageLabelToCode(LanguageCode.ToString());
	if (Normalized == FName(TEXT("th")))
	{
		return TEXT("\u0E44\u0E17\u0E22 (Thai)");
	}
	if (Normalized == FName(TEXT("ja")))
	{
		return TEXT("\u65E5\u672C\u8A9E (Japanese)");
	}
	return TEXT("English");
}

void UVoiceRecognizerSubsystem::SetPreferredLanguageCode(FName LanguageCode)
{
	const FName Normalized = LanguageLabelToCode(LanguageCode.ToString());
	if (PreferredLanguageCode == Normalized)
	{
		return;
	}

	PreferredLanguageCode = Normalized;
	SavePreferredLanguage();
	OnPreferredLanguageChanged.Broadcast(PreferredLanguageCode);
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Preferred default voice language set to '%s'."), *PreferredLanguageCode.ToString());
}

void UVoiceRecognizerSubsystem::SetPreferredLanguageByLabel(const FString& DisplayLabel)
{
	SetPreferredLanguageCode(LanguageLabelToCode(DisplayLabel));
}

FString UVoiceRecognizerSubsystem::GetPreferredLanguageLabel() const
{
	return LanguageCodeToLabel(PreferredLanguageCode);
}

void UVoiceRecognizerSubsystem::LoadSavedPreferredLanguage()
{
	PreferredLanguageCode = FName(TEXT("en"));
	if (!GConfig)
	{
		return;
	}

	FString SavedLang;
	if (GConfig->GetString(TEXT("VoiceCasting"), TEXT("PreferredLanguage"), SavedLang, GGameUserSettingsIni))
	{
		PreferredLanguageCode = LanguageLabelToCode(SavedLang);
	}
}

void UVoiceRecognizerSubsystem::SavePreferredLanguage()
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetString(TEXT("VoiceCasting"), TEXT("PreferredLanguage"), *PreferredLanguageCode.ToString(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::SetPreferredCastInputMode(EVoiceCastInputMode NewMode)
{
	if (PreferredCastInputMode == NewMode)
	{
		return;
	}

	PreferredCastInputMode = NewMode;
	SaveCastInputMode();
	OnPreferredCastInputModeChanged.Broadcast(PreferredCastInputMode);
}

void UVoiceRecognizerSubsystem::LoadSavedCastInputMode()
{
	PreferredCastInputMode = EVoiceCastInputMode::Voice;
	if (!GConfig)
	{
		return;
	}

	int32 ModeInt = 0;
	if (GConfig->GetInt(TEXT("ScrubbyBoo.VoiceCasting"), TEXT("PreferredCastInputMode"), ModeInt, GGameUserSettingsIni))
	{
		PreferredCastInputMode = static_cast<EVoiceCastInputMode>(FMath::Clamp(ModeInt, 0, 2));
	}
}

void UVoiceRecognizerSubsystem::SaveCastInputMode()
{
	if (!GConfig)
	{
		return;
	}

	GConfig->SetInt(TEXT("ScrubbyBoo.VoiceCasting"), TEXT("PreferredCastInputMode"), static_cast<int32>(PreferredCastInputMode), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UVoiceRecognizerSubsystem::HandleBackendStatus(EVoiceBackendState NewState, const FString& StatusMessage)
{
	LastStatusMessage = StatusMessage;
	OnBackendStatusChanged.Broadcast(NewState, StatusMessage);
}

bool UVoiceRecognizerSubsystem::IsGameViewportFocused() const
{
	if (const UGameInstance* GI = GetGameInstance())
	{
		if (const UGameViewportClient* ViewportClient = GI->GetGameViewportClient())
		{
			if (const FViewport* Viewport = ViewportClient->Viewport)
			{
				return Viewport->HasFocus() || Viewport->IsForegroundWindow();
			}
		}
	}
	return true;
}

void UVoiceRecognizerSubsystem::DrawDebugOverlay()
{
	if (!GEngine)
	{
		return;
	}

	const FVoiceBackendMetrics Metrics = GetBackendMetrics();
	const FString MicBar = MakeAsciiMeterBar(GetCurrentMicLevelNormalized());
	const FColor HeaderColor = (Metrics.State == EVoiceBackendState::Ready) ? FColor::Green : FColor::Orange;

	const TCHAR* BackendModeStr = Metrics.bUsingGpu ? TEXT("LOCAL GPU") : TEXT("LOCAL CPU");
	GEngine->AddOnScreenDebugMessage(
		840100,
		0.25f,
		HeaderColor,
		FString::Printf(TEXT("[VoiceCasting] %s [%s | %s] | Model: %s | %s"),
			LexToString(Metrics.State),
			BackendModeStr,
			LexToString(Metrics.PerformanceTier),
			*Metrics.ActiveModelName,
			*Metrics.StatusMessage));

	GEngine->AddOnScreenDebugMessage(
		840101,
		0.25f,
		FColor::Cyan,
		FString::Printf(TEXT("Listening: %s | Lang: %s | VAD: %s | Floor: %.1f dB | Gate: %.1f dB"),
			bIsListening ? TEXT("ON") : TEXT("OFF"),
			*ActiveSession.LanguageCode,
			LexToString(LastBroadcastVADState),
			VAD.GetNoiseFloorDb(),
			VAD.GetEffectiveThresholdDb()));

	GEngine->AddOnScreenDebugMessage(
		840102,
		0.25f,
		FColor::White,
		FString::Printf(TEXT("Mic %s %.1f dB | Utterance: %.2fs | Prompt: \"%s\""),
			*MicBar,
			GetCurrentMicDb(),
			VAD.GetUtteranceDurationSeconds(),
			*ActiveSession.InitialPrompt));

	GEngine->AddOnScreenDebugMessage(
		840103,
		0.25f,
		FColor::Yellow,
		FString::Printf(TEXT("Infer Last: %.0f ms | Avg: %.0f ms | RTF: %.2f | Coalesced Drops: %d"),
			Metrics.LastInferenceMs,
			Metrics.AvgInferenceMs,
			Metrics.RealTimeFactor,
			Metrics.DroppedWindowCount));

	const FString TranscriptLine = LastTranscript.RawText.IsEmpty()
		? TEXT("<none yet>")
		: FString::Printf(TEXT("[%s] \"%s\" (NoSpeech=%.2f, LogP=%.2f)"),
			LastTranscript.bIsFinal ? TEXT("FINAL") : TEXT("LIVE"),
			*LastTranscript.RawText,
			LastTranscript.NoSpeechProb,
			LastTranscript.AvgLogProb);

	GEngine->AddOnScreenDebugMessage(
		840104,
		0.25f,
		FColor::Emerald,
		FString::Printf(TEXT("Transcript: %s"), *TranscriptLine));

	const bool bFocused = !bCaptureOnlyWhenViewportFocused || IsGameViewportFocused();
	GEngine->AddOnScreenDebugMessage(
		840105,
		0.25f,
		bFocused ? FColor::Silver : FColor::Red,
		FString::Printf(TEXT("Device: [%d] %s | Focus Gate: %s"),
			SelectedInputDeviceIndex,
			*GetActiveInputDeviceName(),
			bFocused ? TEXT("OK") : TEXT("PAUSED (Unfocused)")));

	if (bHasActiveTestChant)
	{
		const FColor ChantColor = ActiveTestTracker.IsTerminated()
			? (ActiveTestTracker.DidSucceed() ? FColor::Green : FColor::Red)
			: FColor::Yellow;
		GEngine->AddOnScreenDebugMessage(
			840106,
			0.25f,
			ChantColor,
			FString::Printf(TEXT("Chant: %s"), *ActiveTestTracker.FormatDebugStatusString()));
	}
}

UVoiceRecognizerSubsystem* UVoiceRecognizerSubsystem::ResolveActiveConsoleTarget()
{
	UVoiceRecognizerSubsystem* Fallback = nullptr;
	for (const TWeakObjectPtr<UVoiceRecognizerSubsystem>& InstancePtr : LiveInstances)
	{
		if (UVoiceRecognizerSubsystem* Instance = InstancePtr.Get())
		{
			if (!Fallback)
			{
				Fallback = Instance;
			}
			if (Instance->IsGameViewportFocused())
			{
				return Instance;
			}
		}
	}
	return Fallback;
}

void UVoiceRecognizerSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& ConsoleMgr = IConsoleManager::Get();
	if (ConsoleMgr.FindConsoleObject(TEXT("VoiceCasting.Start")) != nullptr)
	{
		// Already registered by another active GameInstance (e.g., 2-player PIE).
		return;
	}

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.Start"),
		TEXT("Start mic listening: VoiceCasting.Start [en|th|ja] [toggle|push]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				const FString Lang = Args.Num() >= 1 ? Args[0] : TEXT("en");
				const EVoiceActivationMode Mode = (Args.Num() >= 2 && Args[1].Equals(TEXT("push"), ESearchCase::IgnoreCase))
					? EVoiceActivationMode::PushToChant
					: EVoiceActivationMode::ToggleToChant;
				Target->SetDebugOverlayEnabled(true);
				Target->StartListening(Lang, Target->ActiveSession.InitialPrompt, Mode);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.Stop"),
		TEXT("Stop mic listening and flush final Whisper pass."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->StopListening(true);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.Cancel"),
		TEXT("Cancel mic listening without flushing final pass."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->CancelListening();
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.SetPrompt"),
		TEXT("Set Whisper initial_prompt hint: VoiceCasting.SetPrompt <text>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->SetSessionPromptHint(FString::Join(Args, TEXT(" ")));
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.SetModel"),
		TEXT("Reload Whisper model file: VoiceCasting.SetModel <ggml-base-q5_1.bin|ggml-small-q5_1.bin>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				const FString Model = Args.Num() >= 1 ? Args[0] : TEXT("ggml-base-q5_1.bin");
				Target->InitializeBackend(Model);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.SetTier"),
		TEXT("Set performance tier: VoiceCasting.SetTier <auto|high|balanced|fast>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				if (Args.Num() < 1)
				{
					UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Usage: VoiceCasting.SetTier <auto|high|balanced|fast>"));
					return;
				}
				EVoicePerformanceTier Tier = EVoicePerformanceTier::Auto;
				if (Args[0].Equals(TEXT("high"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("highgpu"), ESearchCase::IgnoreCase))
				{
					Tier = EVoicePerformanceTier::HighQualityGPU;
				}
				else if (Args[0].Equals(TEXT("balanced"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("balancedcpu"), ESearchCase::IgnoreCase))
				{
					Tier = EVoicePerformanceTier::BalancedCPU;
				}
				else if (Args[0].Equals(TEXT("fast"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("fastcpu"), ESearchCase::IgnoreCase))
				{
					Tier = EVoicePerformanceTier::FastCPU;
				}
				Target->SetPerformanceTier(Tier);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.ListDevices"),
		TEXT("Log and display all detected microphone input devices."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				const TArray<FVoiceCaptureDeviceEntry> Devices = Target->GetAvailableInputDevices();
				const int32 ActiveIdx = Target->GetSelectedInputDeviceIndex();
				UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Detected %d microphone capture device(s) (active=%d):"), Devices.Num(), ActiveIdx);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(
						840200,
						8.0f,
						FColor::Cyan,
						FString::Printf(TEXT("[VoiceCasting] %d mic device(s) (-1 = OS Default):"), Devices.Num()));
				}
				for (const FVoiceCaptureDeviceEntry& Dev : Devices)
				{
					const TCHAR* Marker = (Dev.DeviceIndex == ActiveIdx) ? TEXT("*") : TEXT(" ");
					const FString Line = FString::Printf(TEXT(" %s [%d] %s (%d ch, %d Hz)"),
						Marker, Dev.DeviceIndex, *Dev.DeviceName, Dev.InputChannels, Dev.PreferredSampleRate);
					UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("%s"), *Line);
					if (GEngine && Dev.DeviceIndex < 10)
					{
						GEngine->AddOnScreenDebugMessage(840201 + Dev.DeviceIndex, 8.0f, FColor::White, Line);
					}
				}
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.SetDevice"),
		TEXT("Select microphone device by index (-1 or 'default' for OS Default): VoiceCasting.SetDevice <index|default>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				if (Args.Num() < 1)
				{
					UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Usage: VoiceCasting.SetDevice <index|default> (run VoiceCasting.ListDevices to view indices)."));
					return;
				}

				int32 DeviceIdx = INDEX_NONE;
				if (!Args[0].Equals(TEXT("default"), ESearchCase::IgnoreCase))
				{
					if (!LexTryParseString(DeviceIdx, *Args[0]))
					{
						UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Invalid device index '%s'. Use an integer or 'default'."), *Args[0]);
						return;
					}
				}

				Target->SetInputDeviceIndex(DeviceIdx);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(
						840215,
						5.0f,
						FColor::Green,
						FString::Printf(TEXT("[VoiceCasting] Mic set to [%d] %s"),
							Target->GetSelectedInputDeviceIndex(),
							*Target->GetActiveInputDeviceName()));
				}
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.ToggleOverlay"),
		TEXT("Toggle the on-screen VoiceCasting debug overlay."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->SetDebugOverlayEnabled(!Target->bDebugOverlayEnabled);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.TestChant"),
		TEXT("Prime a target incantation for live fuzzy tracking: VoiceCasting.TestChant <en|th|ja> <incantation>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				if (Args.Num() < 2)
				{
					UE_LOG(LogScrubbyVoiceCasting, Warning, TEXT("Usage: VoiceCasting.TestChant <en|th|ja> <incantation text>"));
					return;
				}
				const FString Lang = Args[0];
				TArray<FString> IncantationParts;
				for (int32 i = 1; i < Args.Num(); ++i)
				{
					IncantationParts.Add(Args[i]);
				}
				const FString Incantation = FString::Join(IncantationParts, TEXT(" "));
				Target->ActiveSession.LanguageCode = Lang.ToLower();
				Target->Debug_StartTestChant(Lang, Incantation);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.MockSpeak"),
		TEXT("Inject a partial transcript into the active test chant: VoiceCasting.MockSpeak <text>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->Debug_InjectMockTranscript(FString::Join(Args, TEXT(" ")), false);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.MockSpeakFinal"),
		TEXT("Inject a final transcript into the active test chant: VoiceCasting.MockSpeakFinal <text>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				Target->Debug_InjectMockTranscript(FString::Join(Args, TEXT(" ")), true);
			}
		}),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleMgr.RegisterConsoleCommand(
		TEXT("VoiceCasting.SetStreamerMode"),
		TEXT("Enable or disable Streamer Safe Subtitles (hides teammates' custom incantations): VoiceCasting.SetStreamerMode <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UVoiceRecognizerSubsystem* Target = ResolveActiveConsoleTarget())
			{
				const bool bEnable = (Args.Num() >= 1) && (Args[0] == TEXT("1") || Args[0].Equals(TEXT("true"), ESearchCase::IgnoreCase));
				Target->SetStreamerSafeSubtitlesEnabled(bEnable);
			}
		}),
		ECVF_Default));
}

void UVoiceRecognizerSubsystem::UnregisterConsoleCommands()
{
	if (RegisteredConsoleCommands.Num() == 0)
	{
		return;
	}

	IConsoleManager& ConsoleMgr = IConsoleManager::Get();
	for (IConsoleObject* Cmd : RegisteredConsoleCommands)
	{
		if (Cmd)
		{
			ConsoleMgr.UnregisterConsoleObject(Cmd, false);
		}
	}
	RegisteredConsoleCommands.Reset();
}
