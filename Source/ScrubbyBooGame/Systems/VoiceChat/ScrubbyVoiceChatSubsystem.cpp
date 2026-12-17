// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceChat/ScrubbyVoiceChatSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/VoiceInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/VoiceConfig.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatComponent.h"

DEFINE_LOG_CATEGORY(LogScrubbyVoiceChat);

namespace ScrubbyVoiceChatIni
{
	static const TCHAR* SettingsSection = TEXT("ScrubbyBoo.VoiceChat");
	static const TCHAR* PerPlayerSection = TEXT("ScrubbyBoo.VoiceChat.PerPlayer");
}

void UScrubbyVoiceChatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LoadSettingsFromIni();
	LoadPerPlayerPrefsFromIni();
	ApplyNoiseGateToEngine();

	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UScrubbyVoiceChatSubsystem::HandleTicker),
			0.033f);
		RegisterConsoleCommands();
	}

	UE_LOG(LogScrubbyVoiceChat, Log, TEXT("VoiceChatSubsystem initialized (InputMode=%s, NoiseGate=%.3f, MasterVol=%.2f, SelfMuted=%d)."),
		UserSettings.InputMode == EScrubbyVoiceInputMode::OpenMic ? TEXT("OpenMic") : TEXT("PushToTalk"),
		UserSettings.NoiseGateThreshold,
		UserSettings.MasterVoiceVolume,
		UserSettings.bIsSelfMuted ? 1 : 0);
}

void UScrubbyVoiceChatSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();

	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	MicrophoneOutputPatch.Reset();
	Super::Deinitialize();
}

void UScrubbyVoiceChatSubsystem::SetVoiceInputMode(EScrubbyVoiceInputMode NewMode)
{
	if (UserSettings.InputMode == NewMode)
	{
		return;
	}

	UserSettings.InputMode = NewMode;
	SaveSettingsToIni();
	OnVoiceSettingsChanged.Broadcast(UserSettings);
}

EScrubbyVoiceInputMode UScrubbyVoiceChatSubsystem::ToggleVoiceInputMode()
{
	const EScrubbyVoiceInputMode NextMode = (UserSettings.InputMode == EScrubbyVoiceInputMode::OpenMic)
		? EScrubbyVoiceInputMode::PushToTalk
		: EScrubbyVoiceInputMode::OpenMic;
	SetVoiceInputMode(NextMode);
	return UserSettings.InputMode;
}

void UScrubbyVoiceChatSubsystem::SetNoiseGateThreshold(float NewThreshold)
{
	const float Clamped = FMath::Clamp(NewThreshold, 0.0f, 0.5f);
	if (FMath::IsNearlyEqual(UserSettings.NoiseGateThreshold, Clamped))
	{
		return;
	}

	UserSettings.NoiseGateThreshold = Clamped;
	ApplyNoiseGateToEngine();
	SaveSettingsToIni();
	OnVoiceSettingsChanged.Broadcast(UserSettings);
}

void UScrubbyVoiceChatSubsystem::SetMasterVoiceVolume(float NewVolume)
{
	const float Clamped = FMath::Clamp(NewVolume, 0.0f, 2.0f);
	if (FMath::IsNearlyEqual(UserSettings.MasterVoiceVolume, Clamped))
	{
		return;
	}

	UserSettings.MasterVoiceVolume = Clamped;
	SaveSettingsToIni();
	OnVoiceSettingsChanged.Broadcast(UserSettings);
}

void UScrubbyVoiceChatSubsystem::SetSelfMuted(bool bNewSelfMuted)
{
	if (UserSettings.bIsSelfMuted == bNewSelfMuted)
	{
		return;
	}

	UserSettings.bIsSelfMuted = bNewSelfMuted;
	SaveSettingsToIni();
	OnVoiceSettingsChanged.Broadcast(UserSettings);
}

bool UScrubbyVoiceChatSubsystem::ToggleSelfMute()
{
	SetSelfMuted(!UserSettings.bIsSelfMuted);
	return UserSettings.bIsSelfMuted;
}

void UScrubbyVoiceChatSubsystem::SetPlayerMuted(APlayerState* TargetPlayerState, bool bMuted)
{
	const FString NetIdStr = GetPlayerNetIdString(TargetPlayerState);
	if (!NetIdStr.IsEmpty())
	{
		SetPlayerMutedByNetId(NetIdStr, bMuted);
	}
	SyncEngineMuteForPlayer(TargetPlayerState);
}

void UScrubbyVoiceChatSubsystem::SetPlayerMutedByNetId(const FString& NetIdString, bool bMuted)
{
	const FString Key = SanitizeNetIdForIni(NetIdString);
	if (Key.IsEmpty())
	{
		return;
	}

	FPerPlayerVoicePref& Pref = PerPlayerPrefs.FindOrAdd(Key);
	if (Pref.bMuted == bMuted)
	{
		return;
	}

	Pref.bMuted = bMuted;
	SavePerPlayerPrefsToIni();

	// Sync matching PlayerState in active world if present.
	if (UWorld* World = GetWorld())
	{
		if (AGameStateBase* GS = World->GetGameState())
		{
			for (APlayerState* PS : GS->PlayerArray)
			{
				if (SanitizeNetIdForIni(GetPlayerNetIdString(PS)) == Key)
				{
					SyncEngineMuteForPlayer(PS);
				}
			}
		}
	}

	OnPlayerMuteOrVolumeChanged.Broadcast(NetIdString, Pref.bMuted, Pref.Volume);
}

bool UScrubbyVoiceChatSubsystem::IsPlayerMuted(const APlayerState* TargetPlayerState) const
{
	const FString NetIdStr = GetPlayerNetIdString(TargetPlayerState);
	return !NetIdStr.IsEmpty() && IsPlayerMutedByNetId(NetIdStr);
}

bool UScrubbyVoiceChatSubsystem::IsPlayerMutedByNetId(const FString& NetIdString) const
{
	const FString Key = SanitizeNetIdForIni(NetIdString);
	if (const FPerPlayerVoicePref* Pref = PerPlayerPrefs.Find(Key))
	{
		return Pref->bMuted;
	}
	return false;
}

void UScrubbyVoiceChatSubsystem::SetPlayerVolume(APlayerState* TargetPlayerState, float VolumeMultiplier)
{
	const FString NetIdStr = GetPlayerNetIdString(TargetPlayerState);
	if (!NetIdStr.IsEmpty())
	{
		SetPlayerVolumeByNetId(NetIdStr, VolumeMultiplier);
	}
}

void UScrubbyVoiceChatSubsystem::SetPlayerVolumeByNetId(const FString& NetIdString, float VolumeMultiplier)
{
	const FString Key = SanitizeNetIdForIni(NetIdString);
	if (Key.IsEmpty())
	{
		return;
	}

	const float Clamped = FMath::Clamp(VolumeMultiplier, 0.0f, 2.0f);
	FPerPlayerVoicePref& Pref = PerPlayerPrefs.FindOrAdd(Key);
	if (FMath::IsNearlyEqual(Pref.Volume, Clamped))
	{
		return;
	}

	Pref.Volume = Clamped;
	SavePerPlayerPrefsToIni();
	OnPlayerMuteOrVolumeChanged.Broadcast(NetIdString, Pref.bMuted, Pref.Volume);
}

float UScrubbyVoiceChatSubsystem::GetPlayerVolume(const APlayerState* TargetPlayerState) const
{
	const FString NetIdStr = GetPlayerNetIdString(TargetPlayerState);
	return NetIdStr.IsEmpty() ? 1.0f : GetPlayerVolumeByNetId(NetIdStr);
}

float UScrubbyVoiceChatSubsystem::GetPlayerVolumeByNetId(const FString& NetIdString) const
{
	const FString Key = SanitizeNetIdForIni(NetIdString);
	if (const FPerPlayerVoicePref* Pref = PerPlayerPrefs.Find(Key))
	{
		return Pref->Volume;
	}
	return 1.0f;
}

float UScrubbyVoiceChatSubsystem::GetEffectiveVolumeForPlayer(const APlayerState* TargetPlayerState) const
{
	if (IsPlayerMuted(TargetPlayerState))
	{
		return 0.0f;
	}

	return FMath::Clamp(UserSettings.MasterVoiceVolume * GetPlayerVolume(TargetPlayerState), 0.0f, 4.0f);
}

FString UScrubbyVoiceChatSubsystem::GetPlayerNetIdString(const APlayerState* PlayerState)
{
	if (!IsValid(PlayerState))
	{
		return FString();
	}

	const FUniqueNetIdRepl& UniqueId = PlayerState->GetUniqueId();
	return UniqueId.IsValid() ? UniqueId->ToString() : FString();
}

TArray<FScrubbyVoicePlayerEntry> UScrubbyVoiceChatSubsystem::GetConnectedVoicePlayers(UObject* WorldContextObject) const
{
	TArray<FScrubbyVoicePlayerEntry> Results;

	UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	if (!World)
	{
		World = GetWorld();
	}
	if (!World)
	{
		return Results;
	}

	const AGameStateBase* GameState = World->GetGameState();
	if (!GameState)
	{
		return Results;
	}

	const APlayerController* LocalPC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController(World) : nullptr;
	const APlayerState* LocalPS = LocalPC ? LocalPC->PlayerState.Get() : nullptr;

	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (!IsValid(PS))
		{
			continue;
		}

		FScrubbyVoicePlayerEntry Entry;
		Entry.PlayerState = PS;
		Entry.NetIdString = GetPlayerNetIdString(PS);
		Entry.DisplayName = PS->GetPlayerName();
		Entry.bIsLocalPlayer = (PS == LocalPS);
		Entry.bIsMutedLocally = !Entry.bIsLocalPlayer && IsPlayerMuted(PS);
		Entry.VolumeMultiplier = Entry.bIsLocalPlayer ? 1.0f : GetPlayerVolume(PS);

		if (const APawn* Pawn = PS->GetPawn())
		{
			if (const UScrubbyVoiceChatComponent* VoiceComp = Pawn->FindComponentByClass<UScrubbyVoiceChatComponent>())
			{
				Entry.bIsSpeaking = VoiceComp->IsSpeaking();
				Entry.VoiceAmplitude = VoiceComp->GetVoiceAmplitude();
				Entry.VoiceChannel = VoiceComp->GetVoiceChannel();
				Entry.bIsSelfMuted = VoiceComp->IsSelfMuted();
			}
		}
		else if (Entry.bIsLocalPlayer)
		{
			Entry.bIsSpeaking = bLocalMicSpeaking;
			Entry.VoiceAmplitude = SmoothedLocalMicAmplitude;
			Entry.bIsSelfMuted = UserSettings.bIsSelfMuted;
		}

		Results.Add(MoveTemp(Entry));
	}

	return Results;
}

void UScrubbyVoiceChatSubsystem::Debug_SetSimulatedLocalAmplitude(float Amplitude, float DurationSeconds)
{
	SimulatedAmplitude = FMath::Clamp(Amplitude, 0.0f, 1.0f);
	const double Now = FPlatformTime::Seconds();
	SimulatedAmplitudeEndTime = (DurationSeconds > 0.0f && SimulatedAmplitude > 0.0f) ? (Now + DurationSeconds) : -1.0;
}

void UScrubbyVoiceChatSubsystem::SyncEngineMuteForPlayer(APlayerState* TargetPlayerState) const
{
	if (!IsValid(TargetPlayerState))
	{
		return;
	}

	UWorld* World = TargetPlayerState->GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* LocalPC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController(World) : nullptr;
	if (!LocalPC || LocalPC->PlayerState == TargetPlayerState)
	{
		return;
	}

	const FUniqueNetIdRepl& TargetNetId = TargetPlayerState->GetUniqueId();
	if (!TargetNetId.IsValid())
	{
		return;
	}

	if (IsPlayerMuted(TargetPlayerState))
	{
		LocalPC->ServerMutePlayer(TargetNetId);
	}
	else
	{
		LocalPC->ServerUnmutePlayer(TargetNetId);
	}
}

bool UScrubbyVoiceChatSubsystem::HandleTicker(float DeltaTime)
{
	UpdateLocalMicMeter(DeltaTime);
	return true;
}

void UScrubbyVoiceChatSubsystem::UpdateLocalMicMeter(float DeltaTime)
{
	float TargetAmplitude = 0.0f;
	const double Now = FPlatformTime::Seconds();

	if (SimulatedAmplitudeEndTime > Now)
	{
		TargetAmplitude = UserSettings.bIsSelfMuted ? 0.0f : SimulatedAmplitude;
	}
	else if (!UserSettings.bIsSelfMuted)
	{
		EnsureMicrophoneTap();

		bool bGotAudioSamples = false;
		if (MicrophoneOutputPatch.IsValid() && !MicrophoneOutputPatch->IsInputStale())
		{
			constexpr int32 ScratchSize = 1024;
			float Scratch[ScratchSize];
			double SumSq = 0.0;
			int32 TotalSamples = 0;

			while (MicrophoneOutputPatch->GetNumSamplesAvailable() > 0)
			{
				const int32 Popped = MicrophoneOutputPatch->PopAudio(Scratch, ScratchSize, false);
				if (Popped <= 0)
				{
					break;
				}

				for (int32 i = 0; i < Popped; ++i)
				{
					const float Sample = Scratch[i];
					SumSq += static_cast<double>(Sample) * static_cast<double>(Sample);
				}
				TotalSamples += Popped;
				bGotAudioSamples = true;
			}

			if (TotalSamples > 0)
			{
				const float Rms = FMath::Sqrt(static_cast<float>(SumSq / static_cast<double>(TotalSamples)));
				// Scale raw float PCM RMS into an intuitive 0..1 R.E.P.O. meter/mouth range.
				const float Scaled = FMath::Clamp(Rms * 5.0f, 0.0f, 1.0f);
				TargetAmplitude = (Scaled >= UserSettings.NoiseGateThreshold) ? Scaled : 0.0f;
			}
		}

		if (!bGotAudioSamples)
		{
			if (const IOnlineSubsystem* OSS = Online::GetSubsystem(GetWorld()))
			{
				if (const IOnlineVoicePtr VoiceInt = OSS->GetVoiceInterface())
				{
					if (VoiceInt->IsLocalPlayerTalking(0))
					{
						TargetAmplitude = 0.45f;
					}
				}
			}
		}
	}

	const float InterpSpeed = (TargetAmplitude > SmoothedLocalMicAmplitude) ? 26.0f : 12.0f;
	SmoothedLocalMicAmplitude = FMath::FInterpTo(SmoothedLocalMicAmplitude, TargetAmplitude, DeltaTime, InterpSpeed);
	if (SmoothedLocalMicAmplitude < 0.002f && TargetAmplitude <= 0.0f)
	{
		SmoothedLocalMicAmplitude = 0.0f;
	}

	const float SpeakingThreshold = FMath::Max(UserSettings.NoiseGateThreshold, 0.03f);
	const bool bNowSpeaking = !UserSettings.bIsSelfMuted && (SmoothedLocalMicAmplitude >= SpeakingThreshold);
	if (bNowSpeaking != bLocalMicSpeaking)
	{
		bLocalMicSpeaking = bNowSpeaking;
		OnLocalMicSpeakingChanged.Broadcast(bLocalMicSpeaking);
	}
}

void UScrubbyVoiceChatSubsystem::EnsureMicrophoneTap()
{
	if (MicrophoneOutputPatch.IsValid() && !MicrophoneOutputPatch->IsInputStale())
	{
		return;
	}

	IOnlineSubsystem* OSS = Online::GetSubsystem(GetWorld());
	if (!OSS)
	{
		OSS = IOnlineSubsystem::Get();
	}

	if (OSS)
	{
		if (const IOnlineVoicePtr VoiceInt = OSS->GetVoiceInterface())
		{
			MicrophoneOutputPatch = VoiceInt->GetMicrophoneOutput();
		}
	}
}

void UScrubbyVoiceChatSubsystem::ApplyNoiseGateToEngine() const
{
	UVOIPStatics::SetMicThreshold(UserSettings.NoiseGateThreshold);
}

void UScrubbyVoiceChatSubsystem::LoadSettingsFromIni()
{
	UserSettings = FScrubbyVoiceChatUserSettings();
	if (!GConfig)
	{
		return;
	}

	FString ModeStr;
	if (GConfig->GetString(ScrubbyVoiceChatIni::SettingsSection, TEXT("InputMode"), ModeStr, GGameUserSettingsIni))
	{
		UserSettings.InputMode = ModeStr.Equals(TEXT("PushToTalk"), ESearchCase::IgnoreCase)
			? EScrubbyVoiceInputMode::PushToTalk
			: EScrubbyVoiceInputMode::OpenMic;
	}

	float Gate = UserSettings.NoiseGateThreshold;
	if (GConfig->GetFloat(ScrubbyVoiceChatIni::SettingsSection, TEXT("NoiseGateThreshold"), Gate, GGameUserSettingsIni))
	{
		UserSettings.NoiseGateThreshold = FMath::Clamp(Gate, 0.0f, 0.5f);
	}

	float MasterVol = UserSettings.MasterVoiceVolume;
	if (GConfig->GetFloat(ScrubbyVoiceChatIni::SettingsSection, TEXT("MasterVoiceVolume"), MasterVol, GGameUserSettingsIni))
	{
		UserSettings.MasterVoiceVolume = FMath::Clamp(MasterVol, 0.0f, 2.0f);
	}

	bool bSelfMuted = UserSettings.bIsSelfMuted;
	if (GConfig->GetBool(ScrubbyVoiceChatIni::SettingsSection, TEXT("SelfMuted"), bSelfMuted, GGameUserSettingsIni))
	{
		UserSettings.bIsSelfMuted = bSelfMuted;
	}
}

void UScrubbyVoiceChatSubsystem::SaveSettingsToIni() const
{
	if (!GConfig)
	{
		return;
	}

	const TCHAR* ModeStr = (UserSettings.InputMode == EScrubbyVoiceInputMode::PushToTalk)
		? TEXT("PushToTalk")
		: TEXT("OpenMic");

	GConfig->SetString(ScrubbyVoiceChatIni::SettingsSection, TEXT("InputMode"), ModeStr, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbyVoiceChatIni::SettingsSection, TEXT("NoiseGateThreshold"), UserSettings.NoiseGateThreshold, GGameUserSettingsIni);
	GConfig->SetFloat(ScrubbyVoiceChatIni::SettingsSection, TEXT("MasterVoiceVolume"), UserSettings.MasterVoiceVolume, GGameUserSettingsIni);
	GConfig->SetBool(ScrubbyVoiceChatIni::SettingsSection, TEXT("SelfMuted"), UserSettings.bIsSelfMuted, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UScrubbyVoiceChatSubsystem::LoadPerPlayerPrefsFromIni()
{
	PerPlayerPrefs.Reset();
	if (!GConfig)
	{
		return;
	}

	TArray<FString> RawEntries;
	GConfig->GetArray(ScrubbyVoiceChatIni::PerPlayerSection, TEXT("Entries"), RawEntries, GGameUserSettingsIni);

	for (const FString& Line : RawEntries)
	{
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT("|"), false);
		if (Parts.Num() < 3)
		{
			continue;
		}

		const FString Key = SanitizeNetIdForIni(Parts[0]);
		if (Key.IsEmpty())
		{
			continue;
		}

		FPerPlayerVoicePref Pref;
		Pref.bMuted = (FCString::Atoi(*Parts[1]) != 0);
		Pref.Volume = FMath::Clamp(FCString::Atof(*Parts[2]), 0.0f, 2.0f);
		PerPlayerPrefs.Add(Key, Pref);
	}
}

void UScrubbyVoiceChatSubsystem::SavePerPlayerPrefsToIni() const
{
	if (!GConfig)
	{
		return;
	}

	TArray<FString> RawEntries;
	RawEntries.Reserve(PerPlayerPrefs.Num());

	for (const TPair<FString, FPerPlayerVoicePref>& Pair : PerPlayerPrefs)
	{
		// Skip default unmuted 1.0x entries so the INI file stays compact.
		if (!Pair.Value.bMuted && FMath::IsNearlyEqual(Pair.Value.Volume, 1.0f))
		{
			continue;
		}

		RawEntries.Add(FString::Printf(
			TEXT("%s|%d|%.3f"),
			*Pair.Key,
			Pair.Value.bMuted ? 1 : 0,
			Pair.Value.Volume));
	}

	GConfig->SetArray(ScrubbyVoiceChatIni::PerPlayerSection, TEXT("Entries"), RawEntries, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FString UScrubbyVoiceChatSubsystem::SanitizeNetIdForIni(const FString& RawNetId)
{
	FString Sanitized = RawNetId.TrimStartAndEnd();
	Sanitized.ReplaceInline(TEXT("|"), TEXT("_"));
	Sanitized.ReplaceInline(TEXT("\r"), TEXT(""));
	Sanitized.ReplaceInline(TEXT("\n"), TEXT(""));
	return Sanitized;
}

void UScrubbyVoiceChatSubsystem::RegisterConsoleCommands()
{
	if (!StatusConsoleCmd)
	{
		StatusConsoleCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScrubbyVoice.Status"),
			TEXT("Logs ScrubbyBoo 3D Voice Chat state, active subsystem settings, and connected talkers."),
			FConsoleCommandWithArgsDelegate::CreateUObject(this, &UScrubbyVoiceChatSubsystem::HandleConsoleStatus),
			ECVF_Default);
	}

	if (!SimulateAmpConsoleCmd)
	{
		SimulateAmpConsoleCmd = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScrubbyVoice.SimulateAmplitude"),
			TEXT("Usage: ScrubbyVoice.SimulateAmplitude <0..1> [Seconds]. Simulates local mic amplitude for 1-PC PIE testing."),
			FConsoleCommandWithArgsDelegate::CreateUObject(this, &UScrubbyVoiceChatSubsystem::HandleConsoleSimulateAmplitude),
			ECVF_Default);
	}
}

void UScrubbyVoiceChatSubsystem::UnregisterConsoleCommands()
{
	if (StatusConsoleCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(StatusConsoleCmd);
		StatusConsoleCmd = nullptr;
	}

	if (SimulateAmpConsoleCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(SimulateAmpConsoleCmd);
		SimulateAmpConsoleCmd = nullptr;
	}
}

void UScrubbyVoiceChatSubsystem::HandleConsoleStatus(const TArray<FString>& Args)
{
	IOnlineSubsystem* OSS = Online::GetSubsystem(GetWorld());
	const IOnlineVoicePtr VoiceInt = OSS ? OSS->GetVoiceInterface() : nullptr;

	UE_LOG(LogScrubbyVoiceChat, Log, TEXT("=== ScrubbyVoice Status ==="));
	UE_LOG(LogScrubbyVoiceChat, Log, TEXT("OSS=%s VoiceInterface=%s InputMode=%s NoiseGate=%.3f MasterVol=%.2f SelfMuted=%d LocalAmp=%.2f MicTapActive=%d"),
		OSS ? *OSS->GetSubsystemName().ToString() : TEXT("None"),
		VoiceInt.IsValid() ? TEXT("Valid") : TEXT("Null"),
		UserSettings.InputMode == EScrubbyVoiceInputMode::OpenMic ? TEXT("OpenMic") : TEXT("PushToTalk"),
		UserSettings.NoiseGateThreshold,
		UserSettings.MasterVoiceVolume,
		UserSettings.bIsSelfMuted ? 1 : 0,
		SmoothedLocalMicAmplitude,
		(MicrophoneOutputPatch.IsValid() && !MicrophoneOutputPatch->IsInputStale()) ? 1 : 0);

	if (VoiceInt.IsValid())
	{
		UE_LOG(LogScrubbyVoiceChat, Log, TEXT("VoiceDebugState:\n%s"), *VoiceInt->GetVoiceDebugState());
	}

	const TArray<FScrubbyVoicePlayerEntry> Players = GetConnectedVoicePlayers(GetWorld());
	for (const FScrubbyVoicePlayerEntry& Entry : Players)
	{
		UE_LOG(LogScrubbyVoiceChat, Log, TEXT("  Player='%s' NetId='%s' Local=%d Channel=%d Speaking=%d Amp=%.2f SelfMuted=%d MutedLocally=%d Vol=%.2f"),
			*Entry.DisplayName,
			*Entry.NetIdString,
			Entry.bIsLocalPlayer ? 1 : 0,
			static_cast<int32>(Entry.VoiceChannel),
			Entry.bIsSpeaking ? 1 : 0,
			Entry.VoiceAmplitude,
			Entry.bIsSelfMuted ? 1 : 0,
			Entry.bIsMutedLocally ? 1 : 0,
			Entry.VolumeMultiplier);
	}
}

void UScrubbyVoiceChatSubsystem::HandleConsoleSimulateAmplitude(const TArray<FString>& Args)
{
	const float Amp = Args.Num() >= 1 ? FCString::Atof(*Args[0]) : 0.5f;
	const float Duration = Args.Num() >= 2 ? FCString::Atof(*Args[1]) : 2.0f;
	Debug_SetSimulatedLocalAmplitude(Amp, Duration);
	UE_LOG(LogScrubbyVoiceChat, Log, TEXT("Simulating local voice amplitude %.2f for %.2f seconds."), SimulatedAmplitude, Duration);
}
