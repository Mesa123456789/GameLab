// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Audio/VoiceAudioCapture.h"

#include "HAL/PlatformMisc.h"
#include "Misc/ScopeLock.h"

FVoiceAudioCapture::FVoiceAudioCapture()
	: RingBuffer(FVoiceRingBuffer::DefaultCapacity)
	, AliveFlag(MakeShared<std::atomic<bool>, ESPMode::ThreadSafe>(true))
{
}

FVoiceAudioCapture::~FVoiceAudioCapture()
{
	Shutdown();
}

bool FVoiceAudioCapture::GetAvailableDevices(TArray<FVoiceCaptureDeviceEntry>& OutDevices)
{
	OutDevices.Reset();

	Audio::FAudioCapture EnumCapture;
	TArray<Audio::FCaptureDeviceInfo> RawDevices;
	const int32 Result = EnumCapture.GetCaptureDevicesAvailable(RawDevices);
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

void FVoiceAudioCapture::EnsureStreamOpenAsync(int32 DeviceIndex, bool bForceReopen)
{
	if (!AliveFlag.IsValid() || !AliveFlag->load(std::memory_order_acquire))
	{
		return;
	}

	if (!bForceReopen)
	{
		const bool bAlreadyOpenSameDevice = bIsCapturing.load(std::memory_order_acquire)
			&& OpenDeviceIndex.load(std::memory_order_acquire) == DeviceIndex;
		const bool bAlreadyOpeningSameDevice = bStreamOpening.load(std::memory_order_acquire)
			&& DesiredDeviceIndex.load(std::memory_order_acquire) == DeviceIndex;
		if (bAlreadyOpenSameDevice || bAlreadyOpeningSameDevice)
		{
			return;
		}
	}

	DesiredDeviceIndex.store(DeviceIndex, std::memory_order_release);
	const uint64 Gen = DesiredGeneration.fetch_add(1, std::memory_order_acq_rel) + 1;
	bStreamOpening.store(true, std::memory_order_release);

	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> WeakAlive = AliveFlag;
	StreamPipe.Launch(UE_SOURCE_LOCATION, [this, WeakAlive, DeviceIndex, Gen]()
	{
		if (!WeakAlive->load(std::memory_order_acquire) || Gen != DesiredGeneration.load(std::memory_order_acquire))
		{
			return;
		}

#if PLATFORM_WINDOWS
		const bool bCoInitialized = FWindowsPlatformMisc::CoInitialize(ECOMModel::Multithreaded);
#endif

		CloseStreamInternal();
		if (WeakAlive->load(std::memory_order_acquire) && Gen == DesiredGeneration.load(std::memory_order_acquire))
		{
			OpenStreamInternal(DeviceIndex);
		}

#if PLATFORM_WINDOWS
		if (bCoInitialized)
		{
			FWindowsPlatformMisc::CoUninitialize();
		}
#endif

		if (Gen == DesiredGeneration.load(std::memory_order_acquire))
		{
			bStreamOpening.store(false, std::memory_order_release);
		}
	});
}

void FVoiceAudioCapture::SwitchDeviceAsync(int32 DeviceIndex)
{
	EnsureStreamOpenAsync(DeviceIndex, true);
}

void FVoiceAudioCapture::Shutdown()
{
	if (!AliveFlag.IsValid() || !AliveFlag->exchange(false, std::memory_order_acq_rel))
	{
		return;
	}

	bAcceptAudio.store(false, std::memory_order_release);
	DesiredGeneration.fetch_add(1, std::memory_order_acq_rel);
	StreamPipe.WaitUntilEmpty();
	bStreamOpening.store(false, std::memory_order_release);

	CloseStreamInternal();
}

bool FVoiceAudioCapture::OpenStreamInternal(int32 DeviceIndex)
{
	FString ResolvedName;
	int32 ResolvedSampleRate = 48000;
	bool bResolvedName = false;

	if (DeviceIndex >= 0)
	{
		TArray<FVoiceCaptureDeviceEntry> Devices;
		if (GetAvailableDevices(Devices) && Devices.IsValidIndex(DeviceIndex))
		{
			ResolvedName = Devices[DeviceIndex].DeviceName;
			ResolvedSampleRate = Devices[DeviceIndex].PreferredSampleRate > 0 ? Devices[DeviceIndex].PreferredSampleRate : 48000;
			bResolvedName = true;
		}
	}

	if (!bResolvedName)
	{
		Audio::FCaptureDeviceInfo DeviceInfo;
		if (AudioCapture.GetCaptureDeviceInfo(DeviceInfo, DeviceIndex))
		{
			ResolvedName = DeviceInfo.DeviceName;
			ResolvedSampleRate = DeviceInfo.PreferredSampleRate > 0 ? DeviceInfo.PreferredSampleRate : 48000;
		}
		else
		{
			ResolvedName = TEXT("Default Input Device");
			ResolvedSampleRate = 48000;
		}
	}

	{
		FScopeLock Lock(&MetadataMutex);
		ActiveDeviceName = ResolvedName;
	}
	DeviceSampleRate.store(ResolvedSampleRate, std::memory_order_release);

	Resampler.Reset(ScrubbyVoiceConstants::WhisperSampleRateHz);
	RingBuffer.ClearConsumer();
	bResetResamplerRequested.store(false, std::memory_order_release);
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
		OpenDeviceIndex.store(MIN_int32, std::memory_order_release);
		bIsCapturing.store(false, std::memory_order_release);
		UE_LOG(LogScrubbyVoiceCasting, Error, TEXT("Failed to open audio capture stream for device index %d (%s)."), DeviceIndex, *ResolvedName);
		return false;
	}

	if (AudioCapture.GetSampleRate() > 0)
	{
		ResolvedSampleRate = AudioCapture.GetSampleRate();
		DeviceSampleRate.store(ResolvedSampleRate, std::memory_order_release);
	}

	if (!AudioCapture.StartStream())
	{
		UE_LOG(LogScrubbyVoiceCasting, Error, TEXT("Failed to start audio capture stream (%s)."), *ResolvedName);
		AudioCapture.CloseStream();
		OpenDeviceIndex.store(MIN_int32, std::memory_order_release);
		bIsCapturing.store(false, std::memory_order_release);
		return false;
	}

	OpenDeviceIndex.store(DeviceIndex, std::memory_order_release);
	bIsCapturing.store(true, std::memory_order_release);
	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("Started warm mic capture: '%s' @ %d Hz -> 16000 Hz mono."), *ResolvedName, ResolvedSampleRate);
	return true;
}

void FVoiceAudioCapture::CloseStreamInternal()
{
	if (!bIsCapturing.load(std::memory_order_acquire) && !AudioCapture.IsStreamOpen())
	{
		OpenDeviceIndex.store(MIN_int32, std::memory_order_release);
		return;
	}

	bIsCapturing.store(false, std::memory_order_release);
	OpenDeviceIndex.store(MIN_int32, std::memory_order_release);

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
	bResetResamplerRequested.store(true, std::memory_order_release);
}

float FVoiceAudioCapture::GetCurrentNormalizedLevel() const
{
	const float Db = CurrentMicDb.load(std::memory_order_relaxed);
	return FMath::GetMappedRangeValueClamped(FVector2f(-65.0f, -6.0f), FVector2f(0.0f, 1.0f), Db);
}

FString FVoiceAudioCapture::GetActiveDeviceName() const
{
	FScopeLock Lock(&MetadataMutex);
	return ActiveDeviceName;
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
		if (!bMeteringEnabled.load(std::memory_order_acquire))
		{
			CurrentMicDb.store(-96.0f, std::memory_order_relaxed);
			return;
		}

		// Passive Settings mic test bar metering: compute mono RMS directly with zero resampling or ring buffer writes.
		double MeterSumSq = 0.0;
		const float InvChannels = 1.0f / static_cast<float>(NumChannels);
		for (int32 FrameIdx = 0; FrameIdx < NumFrames; ++FrameIdx)
		{
			float MonoSample = 0.0f;
			const int32 BaseIdx = FrameIdx * NumChannels;
			for (int32 Ch = 0; Ch < NumChannels; ++Ch)
			{
				MonoSample += InAudio[BaseIdx + Ch];
			}
			MonoSample *= InvChannels;
			MeterSumSq += static_cast<double>(MonoSample) * static_cast<double>(MonoSample);
		}

		const float Rms = FMath::Sqrt(static_cast<float>(MeterSumSq / static_cast<double>(NumFrames)));
		const float Db = (Rms > 1e-6f) ? (20.0f * FMath::LogX(10.0f, Rms)) : -96.0f;
		CurrentMicDb.store(FMath::Clamp(Db, -96.0f, 0.0f), std::memory_order_relaxed);
		return;
	}

	if (bResetResamplerRequested.exchange(false, std::memory_order_acq_rel))
	{
		Resampler.Reset(ScrubbyVoiceConstants::WhisperSampleRateHz);
	}

	// Fixed stack scratch buffer avoids any heap allocation on the OS audio callback thread.
	constexpr int32 StackScratchCapacity = 4096;
	float Mono16kScratch[StackScratchCapacity];

	const int32 EffectiveSampleRate = SampleRate > 0 ? SampleRate : DeviceSampleRate.load(std::memory_order_relaxed);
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
