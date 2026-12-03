// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"

/**
 * Pure C++ speech-to-text backend abstraction implemented by local Whisper (WhisperLocalBackend).
 */
class SCRUBBYBOOGAME_API IVoiceRecognizerBackend
{
public:
	DECLARE_DELEGATE_OneParam(FOnTranscriptResult, const FVoiceTranscriptPacket& /*Packet*/);
	DECLARE_DELEGATE_TwoParams(FOnBackendStatusChanged, EVoiceBackendState /*NewState*/, const FString& /*StatusMessage*/);

	virtual ~IVoiceRecognizerBackend() = default;

	/** Begins asynchronous backend initialization (local model load). */
	virtual void InitializeAsync(const FString& ModelIdentifier) = 0;

	/** Loads lightweight runtime metadata (e.g., GPU capability check) before initial model selection. */
	virtual void ProbeCapabilities() {}

	/** Shuts down worker tasks and frees native resources synchronously. */
	virtual void Shutdown() = 0;

	/** Configures active language code and prompt hint for the upcoming chant session. */
	virtual void StartSession(const FVoiceSessionParams& SessionParams) = 0;

	/** Submits a 16 kHz mono float PCM window for asynchronous inference. */
	virtual void SubmitAudioWindow(TArray<float>&& Pcm16k, bool bIsFinal, int32 SessionId, int32 SequenceNumber) = 0;

	/** Cancels pending inference work and invalidates in-flight results for prior sessions. */
	virtual void CancelSession(int32 SessionId) = 0;

	/** Returns true when backend is ready to accept transcription windows. */
	virtual bool IsReady() const = 0;

	/** Hints whether GPU acceleration should be used on next InitializeAsync. */
	virtual void SetUseGpu(bool /*bInUseGpu*/) {}

	/** Returns true if the loaded backend DLL/runtime supports GPU acceleration. */
	virtual bool HasGpuSupport() const { return false; }

	/** Returns current backend implementation type. */
	virtual EVoiceBackendType GetBackendType() const = 0;

	/** Returns snapshot of current status and rolling latency metrics. */
	virtual FVoiceBackendMetrics GetMetrics() const = 0;

	/** Registers Game-Thread transcript callback. */
	virtual void SetTranscriptCallback(FOnTranscriptResult InCallback) = 0;

	/** Registers Game-Thread status callback. */
	virtual void SetStatusCallback(FOnBackendStatusChanged InCallback) = 0;
};
