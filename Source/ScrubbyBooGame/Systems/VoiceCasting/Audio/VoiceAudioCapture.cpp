// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Audio/VoiceAudioCapture.h"

FVoiceAudioCapture::FVoiceAudioCapture()
	: RingBuffer(FVoiceRingBuffer::DefaultCapacity)
{
}

FVoiceAudioCapture::~FVoiceAudioCapture()
{
	StopCapture();
}

bool FVoiceAudioCapture::GetAvailableDevices(TArray<FVoiceCaptureDeviceEntry>& OutDevices)
{
	OutDevices.Reset();

	TArray<Audio::FCaptureDeviceInfo> RawDevices;
	const int32 Result = AudioCapture.GetCaptureDevicesAvailable(RawDevices);
	if (Result <= 0 && RawDevices.Num() == 0)
	{
		return false;
	}

	OutDevices.Reserve(RawDevices.Num());
	for (int32 Index = 0; Index < RawDevices.Num(); ++Index)
	{
		FVoiceCaptureDeviceEntry Entry;
		Entry.DeviceIndex = Index;
		Entry.DeviceName = RawDevices[Index].DeviceName;
		Entry.DeviceId = RawDevices[Index].DeviceId;
		Entry.InputChannels = RawDevices[Index].InputChannels;
		Entry.PreferredSampleRate = RawDevices[Index].PreferredSampleRate;
		OutDevices.Add(MoveTemp(Entry));
	}

	return OutDevices.Num() > 0;
}

bool FVoiceAudioCapture::StartCapture(int32 DeviceIndex)
{
	if (IsCapturing())
	{
		StopCapture();
	}

	bool bResolvedName = false;
	if (DeviceIndex >= 0)
	{
		TArray<FVoiceCaptureDeviceEntry> Devices;
		if (GetAvailableDevices(Devices) && Devices.IsValidIndex(DeviceIndex))
		{
			ActiveDeviceName = Devices[DeviceIndex].DeviceName;
			DeviceSampleRate = Devices[DeviceIndex].PreferredSampleRate > 0 ? Devices[DeviceIndex].PreferredSampleRate : 48000;
			bResolvedName = true;
		}
	}

	if (!bResolvedName)
	{
		Audio::FCaptureDeviceInfo DeviceInfo;
		if (AudioCapture.GetCaptureDeviceInfo(DeviceInfo, DeviceIndex))
		{
			ActiveDeviceName = DeviceInfo.DeviceName;
			DeviceSampleRate = DeviceInfo.PreferredSampleRate > 0 ? DeviceInfo.PreferredSampleRate : 48000;
		}
		else
		{
			ActiveDeviceName = TEXT("Default Input Device");
			DeviceSampleRate = 48000;
		}
	}

	Resampler.Reset(ScrubbyVoiceConstants::WhisperSampleRateHz);
	RingBuffer.ClearConsumer();
	CurrentMicDb.store(-96.0f, std::memory_order_relaxed);

	Audio::FAudioCaptureDeviceParams Params;
	Params.DeviceIndex = DeviceIndex;
	Params.bUseHardwareAEC = false;
	Params.PCMAudioEncoding = Audio::EPCMAudioEncoding::FLOATING_POINT_32;

	// UE 5.6: OpenCaptureStream is exported via AUDIOCAPTURECORE_API while OpenAudioCaptureStream lacks UE_API.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	Audio::FOnCaptureFunction CaptureCallback = [this](const float* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double StreamTime, bool bOverFlow)
	{
		OnAudioCaptureCallback(InAudio, NumFrames, NumChannels, SampleRate, StreamTime, bOverFlow);
	};

	constexpr uint32 NumFramesDesired = 512;
	const bool bOpened = AudioCapture.OpenCaptureStream(Params, MoveTemp(CaptureCallback), NumFramesDesired);
	PRAGMA_ENABLE_DEPRECATION_WARNINGS

	if (!bOpened)
	{
		UE_LOG(LogScrubbyVoiceCasting, Error, TEXT("Failed to open audio capture stream for device index %d (%s)."), DeviceIndex, *ActiveDeviceName);
		return false;
	}

	if (AudioCapture.GetSampleRate() > 0)
	{
		DeviceSampleRate = AudioCapture.GetSampleRate();
	}

	if (!AudioCapture.StartStream())
	{
		UE_LOG(LogScrubbyVoiceCasting, Error, TEXT("Failed to start audio capture stream (%s)."), *ActiveDeviceName);
		AudioCapture.CloseStream();
		return false;
	}

	bIsCapturing.store(true, std::memory_order_release);
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Started mic capture: '%s' @ %d Hz -> 16000 Hz mono."), *ActiveDeviceName, DeviceSampleRate);
	return true;
}

void FVoiceAudioCapture::StopCapture()
{
	if (!bIsCapturing.load(std::memory_order_acquire) && !AudioCapture.IsStreamOpen())
	{
		return;
	}

	bIsCapturing.store(false, std::memory_order_release);

	if (AudioCapture.IsCapturing())
	{
		AudioCapture.StopStream();
	}
	if (AudioCapture.IsStreamOpen())
	{
		AudioCapture.CloseStream();
	}

	CurrentMicDb.store(-96.0f, std::memory_order_relaxed);
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Stopped mic capture."));
}

int32 FVoiceAudioCapture::DrainSamples16k(TArray<float>& OutSamples)
{
	const uint32 Available = RingBuffer.GetAvailableCount();
	if (Available == 0)
	{
		return 0;
	}

	const int32 OldNum = OutSamples.Num();
	OutSamples.AddUninitialized(static_cast<int32>(Available));
	const uint32 Read = RingBuffer.Pop(OutSamples.GetData() + OldNum, Available);
	if (Read < Available)
	{
		OutSamples.SetNum(OldNum + static_cast<int32>(Read), EAllowShrinking::No);
	}
	return static_cast<int32>(Read);
}

void FVoiceAudioCapture::ClearBufferedSamples()
{
	RingBuffer.ClearConsumer();
}

float FVoiceAudioCapture::GetCurrentNormalizedLevel() const
{
	const float Db = CurrentMicDb.load(std::memory_order_relaxed);
	return FMath::GetMappedRangeValueClamped(FVector2f(-65.0f, -6.0f), FVector2f(0.0f, 1.0f), Db);
}

void FVoiceAudioCapture::OnAudioCaptureCallback(
	const float* InAudio,
	int32 NumFrames,
	int32 NumChannels,
	int32 SampleRate,
	double /*StreamTime*/,
	bool /*bOverFlow*/)
{
	if (!InAudio || NumFrames <= 0 || NumChannels <= 0 || !bIsCapturing.load(std::memory_order_acquire))
	{
		return;
	}

	if (!bAcceptAudio.load(std::memory_order_acquire))
	{
		CurrentMicDb.store(-96.0f, std::memory_order_relaxed);
		return;
	}

	// Fixed stack scratch buffer avoids any heap allocation on the OS audio callback thread.
	constexpr int32 StackScratchCapacity = 4096;
	float Mono16kScratch[StackScratchCapacity];

	const int32 EffectiveSampleRate = SampleRate > 0 ? SampleRate : DeviceSampleRate;
	int32 FrameOffset = 0;
	double SumSq = 0.0;
	int32 TotalMonoSamples = 0;

	// Chunk large callbacks safely if needed.
	while (FrameOffset < NumFrames)
	{
		const int32 FramesThisChunk = FMath::Min(NumFrames - FrameOffset, StackScratchCapacity);
		const float* ChunkPtr = InAudio + (FrameOffset * NumChannels);

		const int32 Produced = Resampler.ProcessInterleaved(
			ChunkPtr,
			FramesThisChunk,
			NumChannels,
			EffectiveSampleRate,
			Mono16kScratch,
			StackScratchCapacity);

		if (Produced > 0)
		{
			for (int32 i = 0; i < Produced; ++i)
			{
				const float Sample = Mono16kScratch[i];
				SumSq += static_cast<double>(Sample) * static_cast<double>(Sample);
			}
			TotalMonoSamples += Produced;
			RingBuffer.Push(Mono16kScratch, static_cast<uint32>(Produced));
		}

		FrameOffset += FramesThisChunk;
	}

	if (TotalMonoSamples > 0)
	{
		const float Rms = FMath::Sqrt(static_cast<float>(SumSq / static_cast<double>(TotalMonoSamples)));
		const float Db = 20.0f * FMath::LogX(10.0f, FMath::Max(Rms, 1e-5f));
		CurrentMicDb.store(FMath::Clamp(Db, -96.0f, 0.0f), std::memory_order_relaxed);
	}
}
