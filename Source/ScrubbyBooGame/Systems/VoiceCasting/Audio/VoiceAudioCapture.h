// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AudioCaptureCore.h"
#include "Systems/VoiceCasting/Audio/VoiceRingBuffer.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include <atomic>

/**
 * Real-time microphone capture wrapper over UE5 Audio::FAudioCapture (WASAPI shared mode on Windows).
 * Resamples audio directly on the capture thread into a lock-free 16 kHz mono ring buffer
 * with zero heap allocations per callback.
 */
class SCRUBBYBOOGAME_API FVoiceAudioCapture
{
public:
	FVoiceAudioCapture();
	~FVoiceAudioCapture();

	FVoiceAudioCapture(const FVoiceAudioCapture&) = delete;
	FVoiceAudioCapture& operator=(const FVoiceAudioCapture&) = delete;

	/** Enumerates available OS microphone capture devices. */
	bool GetAvailableDevices(TArray<FVoiceCaptureDeviceEntry>& OutDevices);

	/** Opens and starts capturing from the specified device (-1 for OS default). */
	bool StartCapture(int32 DeviceIndex = INDEX_NONE);

	/** Stops and closes the active capture stream. */
	void StopCapture();

	/** Returns true if a microphone stream is actively capturing. */
	bool IsCapturing() const { return bIsCapturing.load(std::memory_order_acquire); }

	/** Sets whether incoming mic frames are accepted (used for PIE window-focus gating). */
	void SetAcceptAudio(bool bInAcceptAudio) { bAcceptAudio.store(bInAcceptAudio, std::memory_order_release); }

	/** Drains all currently queued 16 kHz mono float samples into OutSamples. */
	int32 DrainSamples16k(TArray<float>& OutSamples);

	/** Clears any buffered samples in the ring buffer. */
	void ClearBufferedSamples();

	/** Returns latest instantaneous microphone RMS level in dBFS (-96..0). */
	float GetCurrentMicDb() const { return CurrentMicDb.load(std::memory_order_relaxed); }

	/** Returns latest microphone level mapped to 0..1 for HUD meters. */
	float GetCurrentNormalizedLevel() const;

	/** Returns active device sample rate reported by AudioCaptureCore. */
	int32 GetDeviceSampleRate() const { return DeviceSampleRate; }

	/** Returns active device name. */
	const FString& GetActiveDeviceName() const { return ActiveDeviceName; }

private:
	void OnAudioCaptureCallback(const float* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double StreamTime, bool bOverFlow);

	Audio::FAudioCapture AudioCapture;
	FVoiceRingBuffer RingBuffer;
	FVoiceLinearResampler Resampler;

	std::atomic<bool> bIsCapturing{ false };
	std::atomic<bool> bAcceptAudio{ true };
	std::atomic<float> CurrentMicDb{ -96.0f };

	int32 DeviceSampleRate = 48000;
	FString ActiveDeviceName;
};
