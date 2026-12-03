// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include <atomic>

/**
 * Lock-free Single-Producer Single-Consumer (SPSC) circular buffer for 16 kHz mono float32 PCM.
 * Producer: OS Audio Capture Thread. Consumer: Game Thread draining into VAD.
 * Zero heap allocations after construction.
 */
class FVoiceRingBuffer
{
public:
	static constexpr uint32 DefaultCapacity = 262144; // 2^18 floats (~16.38 s at 16 kHz)

	explicit FVoiceRingBuffer(uint32 InPowerOfTwoCapacity = DefaultCapacity)
	{
		check(FMath::IsPowerOfTwo(InPowerOfTwoCapacity));
		Capacity = InPowerOfTwoCapacity;
		IndexMask = Capacity - 1;
		Buffer.SetNumZeroed(static_cast<int32>(Capacity));
	}

	/** Pushes up to Count samples; if full, drops oldest unread or truncates incoming cleanly without allocation. */
	uint32 Push(const float* Data, uint32 Count)
	{
		if (!Data || Count == 0)
		{
			return 0;
		}

		const uint32 WriteIdx = WriteIndex.load(std::memory_order_relaxed);
		const uint32 ReadIdx = ReadIndex.load(std::memory_order_acquire);
		const uint32 Used = WriteIdx - ReadIdx;
		const uint32 Free = Capacity - Used;
		const uint32 ToWrite = FMath::Min(Count, Free);

		if (ToWrite == 0)
		{
			OverflowCount.fetch_add(1, std::memory_order_relaxed);
			return 0;
		}

		const uint32 StartPos = WriteIdx & IndexMask;
		const uint32 FirstChunk = FMath::Min(ToWrite, Capacity - StartPos);
		FMemory::Memcpy(&Buffer[StartPos], Data, FirstChunk * sizeof(float));

		const uint32 SecondChunk = ToWrite - FirstChunk;
		if (SecondChunk > 0)
		{
			FMemory::Memcpy(&Buffer[0], Data + FirstChunk, SecondChunk * sizeof(float));
		}

		WriteIndex.store(WriteIdx + ToWrite, std::memory_order_release);
		return ToWrite;
	}

	/** Pops up to MaxCount samples into OutData. Returns actual sample count popped. */
	uint32 Pop(float* OutData, uint32 MaxCount)
	{
		if (!OutData || MaxCount == 0)
		{
			return 0;
		}

		const uint32 ReadIdx = ReadIndex.load(std::memory_order_relaxed);
		const uint32 WriteIdx = WriteIndex.load(std::memory_order_acquire);
		const uint32 Available = WriteIdx - ReadIdx;
		const uint32 ToRead = FMath::Min(MaxCount, Available);

		if (ToRead == 0)
		{
			return 0;
		}

		const uint32 StartPos = ReadIdx & IndexMask;
		const uint32 FirstChunk = FMath::Min(ToRead, Capacity - StartPos);
		FMemory::Memcpy(OutData, &Buffer[StartPos], FirstChunk * sizeof(float));

		const uint32 SecondChunk = ToRead - FirstChunk;
		if (SecondChunk > 0)
		{
			FMemory::Memcpy(OutData + FirstChunk, &Buffer[0], SecondChunk * sizeof(float));
		}

		ReadIndex.store(ReadIdx + ToRead, std::memory_order_release);
		return ToRead;
	}

	/** Clears buffered audio from the consumer side. */
	void ClearConsumer()
	{
		const uint32 WriteIdx = WriteIndex.load(std::memory_order_acquire);
		ReadIndex.store(WriteIdx, std::memory_order_release);
	}

	uint32 GetAvailableCount() const
	{
		const uint32 WriteIdx = WriteIndex.load(std::memory_order_acquire);
		const uint32 ReadIdx = ReadIndex.load(std::memory_order_acquire);
		return WriteIdx - ReadIdx;
	}

	uint32 GetOverflowCount() const
	{
		return OverflowCount.load(std::memory_order_relaxed);
	}

private:
	TArray<float> Buffer;
	uint32 Capacity = DefaultCapacity;
	uint32 IndexMask = DefaultCapacity - 1;
	std::atomic<uint32> WriteIndex{ 0 };
	std::atomic<uint32> ReadIndex{ 0 };
	std::atomic<uint32> OverflowCount{ 0 };
};

/**
 * Stateful mono downmixer and fractional-phase linear resampler (InSampleRate -> TargetSampleRate).
 * Designed for zero-allocation execution inside the real-time OS audio callback thread.
 */
class FVoiceLinearResampler
{
public:
	void Reset(int32 InTargetSampleRate = 16000)
	{
		TargetSampleRate = FMath::Max(8000, InTargetSampleRate);
		FractionalPos = 0.0;
		LastMonoSample = 0.0f;
		bHasLastSample = false;
	}

	/**
	 * Converts interleaved float PCM frames into mono samples at TargetSampleRate.
	 * Returns number of output samples written to OutBuffer (never exceeds OutCapacity).
	 */
	int32 ProcessInterleaved(
		const float* InAudio,
		int32 NumFrames,
		int32 NumChannels,
		int32 InSampleRate,
		float* OutBuffer,
		int32 OutCapacity)
	{
		if (!InAudio || NumFrames <= 0 || NumChannels <= 0 || InSampleRate <= 0 || !OutBuffer || OutCapacity <= 0)
		{
			return 0;
		}

		auto GetMonoFrame = [InAudio, NumChannels](int32 FrameIdx) -> float
		{
			if (NumChannels == 1)
			{
				return InAudio[FrameIdx];
			}
			const int32 Base = FrameIdx * NumChannels;
			float Sum = 0.0f;
			for (int32 Ch = 0; Ch < NumChannels; ++Ch)
			{
				Sum += InAudio[Base + Ch];
			}
			return Sum / static_cast<float>(NumChannels);
		};

		if (InSampleRate == TargetSampleRate)
		{
			const int32 CopyCount = FMath::Min(NumFrames, OutCapacity);
			for (int32 i = 0; i < CopyCount; ++i)
			{
				OutBuffer[i] = GetMonoFrame(i);
			}
			LastMonoSample = GetMonoFrame(CopyCount - 1);
			bHasLastSample = true;
			return CopyCount;
		}

		const double Step = static_cast<double>(InSampleRate) / static_cast<double>(TargetSampleRate);
		if (!bHasLastSample)
		{
			LastMonoSample = GetMonoFrame(0);
			bHasLastSample = true;
		}

		int32 OutCount = 0;
		double Pos = FractionalPos;
		const double MaxPos = static_cast<double>(NumFrames - 1);

		while (Pos <= MaxPos && OutCount < OutCapacity)
		{
			float SampleA = 0.0f;
			float SampleB = 0.0f;
			double Alpha = 0.0;

			if (Pos < 0.0)
			{
				// Interpolate between previous callback's last sample (-1) and frame 0.
				SampleA = LastMonoSample;
				SampleB = GetMonoFrame(0);
				Alpha = Pos + 1.0;
			}
			else
			{
				const int32 Idx0 = static_cast<int32>(Pos);
				const int32 Idx1 = FMath::Min(Idx0 + 1, NumFrames - 1);
				SampleA = GetMonoFrame(Idx0);
				SampleB = GetMonoFrame(Idx1);
				Alpha = Pos - static_cast<double>(Idx0);
			}

			OutBuffer[OutCount++] = static_cast<float>(SampleA + (SampleB - SampleA) * Alpha);
			Pos += Step;
		}

		// Shift relative to the end of this block so next callback starts seamlessly near [-1, 0).
		FractionalPos = Pos - static_cast<double>(NumFrames);
		LastMonoSample = GetMonoFrame(NumFrames - 1);
		return OutCount;
	}

private:
	int32 TargetSampleRate = 16000;
	double FractionalPos = 0.0;
	float LastMonoSample = 0.0f;
	bool bHasLastSample = false;
};
