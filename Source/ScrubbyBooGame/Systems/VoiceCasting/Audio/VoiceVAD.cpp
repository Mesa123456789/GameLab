// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Audio/VoiceVAD.h"

namespace
{
	void AppendRollingUtteranceFrame(TArray<float>& UtteranceBuffer, const float* Frame, int32 FrameSamples, int32 MaxUtteranceSamples)
	{
		if (UtteranceBuffer.Num() + FrameSamples > MaxUtteranceSamples)
		{
			const int32 Excess = (UtteranceBuffer.Num() + FrameSamples) - MaxUtteranceSamples;
			// Drop at least 1 second from the front so rolling long chants amortize memmove cleanly.
			const int32 TrimCount = FMath::Min(UtteranceBuffer.Num(), FMath::Max(Excess, ScrubbyVoiceConstants::WhisperSampleRateHz));
			UtteranceBuffer.RemoveAt(0, TrimCount, EAllowShrinking::No);
		}
		UtteranceBuffer.Append(Frame, FrameSamples);
	}
}

FVoiceVAD::FVoiceVAD()
{
	Configure(FVoiceVADConfig());
}

void FVoiceVAD::Configure(const FVoiceVADConfig& InConfig)
{
	Config = InConfig;
	MaxPreRollSamples = FMath::Max(FrameSizeSamples, FMath::RoundToInt((Config.PreRollMs / 1000.0f) * ScrubbyVoiceConstants::WhisperSampleRateHz));
	MaxUtteranceSamples = FMath::Max(ScrubbyVoiceConstants::WhisperSampleRateHz, FMath::RoundToInt(Config.MaxUtteranceSeconds * ScrubbyVoiceConstants::WhisperSampleRateHz));
	ResetUtterance();
}

void FVoiceVAD::ResetUtterance()
{
	State = EVoiceVADState::Silence;
	AttackAccumMs = 0.0f;
	HangoverAccumMs = 0.0f;
	bSpeechEndedFlag = false;
	PendingFrameRemainder.Reset();
	PreRollBuffer.Reset();
	UtteranceBuffer.Reset();
	CompletedUtteranceSnapshot.Reset();
}

void FVoiceVAD::ResetAll()
{
	ResetUtterance();
	NoiseFloorDb = -58.0f;
	bNoiseFloorInitialized = false;
}

float FVoiceVAD::GetEffectiveThresholdDb() const
{
	return FMath::Max(Config.SpeechThresholdDb, NoiseFloorDb + Config.SnrMarginDb);
}

float FVoiceVAD::GetUtteranceDurationSeconds() const
{
	const int32 SampleCount = UtteranceBuffer.Num() > 0 ? UtteranceBuffer.Num() : CompletedUtteranceSnapshot.Num();
	return static_cast<float>(SampleCount) / static_cast<float>(ScrubbyVoiceConstants::WhisperSampleRateHz);
}

bool FVoiceVAD::HasActiveUtterance(float MinimumSeconds) const
{
	const int32 MinSamples = FMath::RoundToInt(MinimumSeconds * ScrubbyVoiceConstants::WhisperSampleRateHz);
	return UtteranceBuffer.Num() >= MinSamples || CompletedUtteranceSnapshot.Num() >= MinSamples;
}

void FVoiceVAD::GetSlidingWindow(float MaxWindowSeconds, TArray<float>& OutWindow) const
{
	OutWindow.Reset();
	const TArray<float>& Source = UtteranceBuffer.Num() > 0 ? UtteranceBuffer : CompletedUtteranceSnapshot;
	if (Source.Num() == 0)
	{
		return;
	}

	const int32 MaxSamples = FMath::Max(FrameSizeSamples, FMath::RoundToInt(MaxWindowSeconds * ScrubbyVoiceConstants::WhisperSampleRateHz));
	const int32 StartIdx = FMath::Max(0, Source.Num() - MaxSamples);
	const int32 Count = Source.Num() - StartIdx;
	OutWindow.Append(Source.GetData() + StartIdx, Count);
}

void FVoiceVAD::GetFullUtterance(TArray<float>& OutAudio) const
{
	OutAudio.Reset();
	const TArray<float>& Source = UtteranceBuffer.Num() > 0 ? UtteranceBuffer : CompletedUtteranceSnapshot;
	if (Source.Num() > 0)
	{
		OutAudio.Append(Source);
	}
}

bool FVoiceVAD::ConsumeSpeechEndedFlag()
{
	const bool bWasSet = bSpeechEndedFlag;
	bSpeechEndedFlag = false;
	return bWasSet;
}

void FVoiceVAD::ProcessSamples(TArrayView<const float> Samples16k)
{
	if (Samples16k.Num() <= 0)
	{
		return;
	}

	PendingFrameRemainder.Append(Samples16k.GetData(), Samples16k.Num());

	int32 Offset = 0;
	while (PendingFrameRemainder.Num() - Offset >= FrameSizeSamples)
	{
		ProcessFrame(PendingFrameRemainder.GetData() + Offset);
		Offset += FrameSizeSamples;
	}

	if (Offset > 0)
	{
		PendingFrameRemainder.RemoveAt(0, Offset, EAllowShrinking::No);
	}
}

void FVoiceVAD::ProcessFrame(const float* Frame320)
{
	double SumSq = 0.0;
	int32 ZeroCrossings = 0;
	float PrevSample = Frame320[0];

	for (int32 i = 0; i < FrameSizeSamples; ++i)
	{
		const float Sample = Frame320[i];
		SumSq += static_cast<double>(Sample) * static_cast<double>(Sample);
		if (i > 0 && ((Sample >= 0.0f && PrevSample < 0.0f) || (Sample < 0.0f && PrevSample >= 0.0f)))
		{
			++ZeroCrossings;
		}
		PrevSample = Sample;
	}

	const float Rms = FMath::Sqrt(static_cast<float>(SumSq / static_cast<double>(FrameSizeSamples)));
	const float FrameDb = FMath::Clamp(20.0f * FMath::LogX(10.0f, FMath::Max(Rms, 1e-5f)), -96.0f, 0.0f);
	const float Zcr = static_cast<float>(ZeroCrossings) / static_cast<float>(FrameSizeSamples - 1);

	const float EffectiveThreshold = GetEffectiveThresholdDb();
	const bool bEnergyActive = FrameDb >= EffectiveThreshold;
	const bool bZcrValid = (Zcr >= Config.MinZCR) && (Zcr <= Config.MaxZCR);
	const bool bFrameIsSpeech = bEnergyActive && (State != EVoiceVADState::Silence || bZcrValid);

	if (State == EVoiceVADState::Silence)
	{
		if (!bEnergyActive)
		{
			if (!bNoiseFloorInitialized)
			{
				NoiseFloorDb = FMath::Clamp(FrameDb, -75.0f, -35.0f);
				bNoiseFloorInitialized = true;
			}
			else
			{
				// Fast downward adaptation, slow upward adaptation so sudden speech does not raise floor.
				const float Alpha = (FrameDb < NoiseFloorDb) ? 0.12f : 0.02f;
				NoiseFloorDb = FMath::Clamp(FMath::Lerp(NoiseFloorDb, FrameDb, Alpha), -80.0f, -28.0f);
			}
		}

		AppendToPreRoll(Frame320, FrameSizeSamples);

		if (bFrameIsSpeech)
		{
			AttackAccumMs += FrameDurationMs;
			if (AttackAccumMs >= Config.AttackMs)
			{
				State = EVoiceVADState::Speech;
				AttackAccumMs = 0.0f;
				HangoverAccumMs = 0.0f;
				CompletedUtteranceSnapshot.Reset();
				UtteranceBuffer.Reset();
				FlushPreRollIntoUtterance();
			}
		}
		else
		{
			AttackAccumMs = 0.0f;
		}
	}
	else if (State == EVoiceVADState::Speech)
	{
		AppendRollingUtteranceFrame(UtteranceBuffer, Frame320, FrameSizeSamples, MaxUtteranceSamples);

		if (bFrameIsSpeech)
		{
			HangoverAccumMs = 0.0f;
		}
		else
		{
			State = EVoiceVADState::Hangover;
			HangoverAccumMs = FrameDurationMs;
		}
	}
	else // EVoiceVADState::Hangover
	{
		AppendRollingUtteranceFrame(UtteranceBuffer, Frame320, FrameSizeSamples, MaxUtteranceSamples);

		if (bFrameIsSpeech)
		{
			State = EVoiceVADState::Speech;
			HangoverAccumMs = 0.0f;
		}
		else
		{
			HangoverAccumMs += FrameDurationMs;
			if (HangoverAccumMs >= Config.HangoverMs)
			{
				State = EVoiceVADState::Silence;
				HangoverAccumMs = 0.0f;
				AttackAccumMs = 0.0f;
				PreRollBuffer.Reset();

				if (UtteranceBuffer.Num() >= FMath::RoundToInt(0.20f * ScrubbyVoiceConstants::WhisperSampleRateHz))
				{
					CompletedUtteranceSnapshot = MoveTemp(UtteranceBuffer);
					UtteranceBuffer.Reset();
					bSpeechEndedFlag = true;
				}
				else
				{
					UtteranceBuffer.Reset();
				}
			}
		}
	}
}

void FVoiceVAD::AppendToPreRoll(const float* Samples, int32 Count)
{
	PreRollBuffer.Append(Samples, Count);
	const int32 Excess = PreRollBuffer.Num() - MaxPreRollSamples;
	if (Excess > 0)
	{
		PreRollBuffer.RemoveAt(0, Excess, EAllowShrinking::No);
	}
}

void FVoiceVAD::FlushPreRollIntoUtterance()
{
	if (PreRollBuffer.Num() > 0)
	{
		const int32 CopyCount = FMath::Min(PreRollBuffer.Num(), MaxUtteranceSamples);
		UtteranceBuffer.Append(PreRollBuffer.GetData() + (PreRollBuffer.Num() - CopyCount), CopyCount);
		PreRollBuffer.Reset();
	}
}
