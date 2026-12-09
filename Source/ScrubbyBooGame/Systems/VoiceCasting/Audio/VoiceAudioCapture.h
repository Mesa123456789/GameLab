// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AudioCaptureCore.h"
#include "HAL/CriticalSection.h"
#include "Systems/VoiceCasting/Audio/VoiceRingBuffer.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "Tasks/Pipe.h"
#include <atomic>

/**
 * Real-time microphone capture wrapper over UE5 Audio::FAudioCapture (WASAPI shared mode on Windows).
 * Keeps the OS capture stream warm across chants, opening/closing asynchronously on a background pipe
 * so chant start/stop never stalls the Game Thread, and resamples audio on the capture thread into a
 * lock-free 16 kHz mono ring buffer with zero heap allocations per callback.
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

	/** Asynchronously opens (or keeps open) the warm capture stream for the specified device (-1 for OS default). */
	void EnsureStreamOpenAsync(int32 DeviceIndex = INDEX_NONE, bool bForceReopen = false);

	/** Asynchronously closes the current capture stream and reopens it on the newly selected device. */
	void SwitchDeviceAsync(int32 DeviceIndex);

	/** Stops accepting audio, drains any pending stream task, and closes the active capture stream. */
	void Shutdown();

	/** Returns true if a microphone stream is actively capturing. */
	bool IsCapturing() const { return bIsCapturing.load(std::memory_order_acquire); }

	/** Returns true while an asynchronous stream open/switch is in flight. */
	bool IsOpening() const { return bStreamOpening.load(std::memory_order_acquire); }

	/** Sets whether incoming mic frames are accepted (gates warm stream between chants and on focus loss). */
	void SetAcceptAudio(bool bInAcceptAudio) { bAcceptAudio.store(bInAcceptAudio, std::memory_order_release); }

	/** Enables lightweight RMS metering on the warm mic stream even when bAcceptAudio is false (e.g. Settings mic test bar). */
	void SetMeteringEnabled(bool bInMeteringEnabled) { bMeteringEnabled.store(bInMeteringEnabled, std::memory_order_release); }

	/** Returns true when passive mic level metering is enabled. */
	bool IsMeteringEnabled() const { return bMeteringEnabled.load(std::memory_order_acquire); }

	/** Drains all currently queued 16 kHz mono float samples into OutSamples. */
	int32 DrainSamples16k(TArray<float>& OutSamples);

	/** Clears any buffered samples in the ring buffer and schedules a resampler reset on the audio thread. */
	void ClearBufferedSamples();

	/** Returns latest instantaneous microphone RMS level in dBFS (-96..0). */
	float GetCurrentMicDb() const { return CurrentMicDb.load(std::memory_order_relaxed); }

	/** Returns latest microphone level mapped to 0..1 for HUD meters. */
	float GetCurrentNormalizedLevel() const;

	/** Returns active device sample rate reported by AudioCaptureCore. */
	int32 GetDeviceSampleRate() const { return DeviceSampleRate.load(std::memory_order_acquire); }

	/** Returns active device name (thread-safe copy). */
	FString GetActiveDeviceName() const;

private:
	bool OpenStreamInternal(int32 DeviceIndex);
	void CloseStreamInternal();
	void OnAudioCaptureCallback(const float* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double StreamTime, bool bOverFlow);

	Audio::FAudioCapture AudioCapture;
	FVoiceRingBuffer RingBuffer;
	FVoiceLinearResampler Resampler;

	UE::Tasks::FPipe StreamPipe{ UE_SOURCE_LOCATION };
	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> AliveFlag;

	std::atomic<uint64> DesiredGeneration{ 0 };
	std::atomic<int32> DesiredDeviceIndex{ INDEX_NONE };
	std::atomic<int32> OpenDeviceIndex{ MIN_int32 };
	std::atomic<bool> bStreamOpening{ false };
	std::atomic<bool> bIsCapturing{ false };
	std::atomic<bool> bAcceptAudio{ false };
	std::atomic<bool> bMeteringEnabled{ false };
	std::atomic<bool> bResetResamplerRequested{ false };
	std::atomic<float> CurrentMicDb{ -96.0f };
	std::atomic<int32> DeviceSampleRate{ 48000 };

	mutable FCriticalSection MetadataMutex;
	FString ActiveDeviceName;
};
