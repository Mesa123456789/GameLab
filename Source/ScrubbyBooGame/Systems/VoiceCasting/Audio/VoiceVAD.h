// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"

/**
 * Adaptive Voice Activity Detector (RMS energy + Zero-Crossing Rate + pre-roll + hangover)
 * operating on 16 kHz mono float32 audio. Maintains the active utterance buffer and serves
 * sliding-window audio slices for incremental Whisper transcription.
 */
class SCRUBBYBOOGAME_API FVoiceVAD
{
public:
	static constexpr int32 FrameSizeSamples = 320; // 20 ms @ 16 kHz
	static constexpr float FrameDurationMs = 20.0f;

	FVoiceVAD();

	/** Updates VAD configuration and resets internal buffers cleanly. */
	void Configure(const FVoiceVADConfig& InConfig);

	/** Resets current utterance state while preserving calibrated noise floor estimate. */
	void ResetUtterance();

	/** Full reset including ambient noise floor estimate. */
	void ResetAll();

	/** Feeds newly drained 16 kHz mono samples into the VAD state machine. */
	void ProcessSamples(TArrayView<const float> Samples16k);

	/** Returns current VAD state (Silence, Speech, Hangover). */
	EVoiceVADState GetState() const { return State; }

	/** Returns current adaptive ambient noise floor estimate in dBFS. */
	float GetNoiseFloorDb() const { return NoiseFloorDb; }

	/** Returns effective dB threshold currently gating speech onset. */
	float GetEffectiveThresholdDb() const;

	/** Returns total duration in seconds of speech currently accumulated in the active utterance. */
	float GetUtteranceDurationSeconds() const;

	/** Returns true if the active utterance holds at least MinimumSeconds of audio. */
	bool HasActiveUtterance(float MinimumSeconds = 0.2f) const;

	/** Copies up to MaxWindowSeconds from the active utterance (tail-clamped) into OutWindow. */
	void GetSlidingWindow(float MaxWindowSeconds, TArray<float>& OutWindow) const;

	/** Copies the entire active utterance buffer into OutAudio. */
	void GetFullUtterance(TArray<float>& OutAudio) const;

	/** Returns true once when VAD transitions from Speech/Hangover back to Silence with valid audio. */
	bool ConsumeSpeechEndedFlag();

private:
	void ProcessFrame(const float* Frame320);
	void AppendToPreRoll(const float* Samples, int32 Count);
	void FlushPreRollIntoUtterance();

	FVoiceVADConfig Config;
	EVoiceVADState State = EVoiceVADState::Silence;

	float NoiseFloorDb = -58.0f;
	bool bNoiseFloorInitialized = false;

	float AttackAccumMs = 0.0f;
	float HangoverAccumMs = 0.0f;
	bool bSpeechEndedFlag = false;

	TArray<float> PendingFrameRemainder;
	TArray<float> PreRollBuffer;
	TArray<float> UtteranceBuffer;
	TArray<float> CompletedUtteranceSnapshot;

	int32 MaxPreRollSamples = 3840;
	int32 MaxUtteranceSamples = 160000;
};
