// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Recognition/WhisperLocalBackend.h"

#include "Async/Async.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"

namespace
{
	constexpr float MaxNoSpeechProbThreshold = 0.65f;
}

FWhisperLocalBackend::FWhisperLocalBackend()
	: AliveFlag(MakeShared<std::atomic<bool>, ESPMode::ThreadSafe>(true))
{
	const int32 CoreCount = FPlatformMisc::NumberOfCores();
	InferenceThreads.store(FMath::Clamp(CoreCount - 2, 2, 6), std::memory_order_relaxed);

	FScopeLock Lock(&MetricsMutex);
	Metrics.BackendType = EVoiceBackendType::LocalWhisper;
	Metrics.State = EVoiceBackendState::Uninitialized;
	Metrics.StatusMessage = TEXT("Not initialized");
}

FWhisperLocalBackend::~FWhisperLocalBackend()
{
	Shutdown();
}

FString FWhisperLocalBackend::ResolveModelPath(const FString& ModelFileNameOrPath)
{
	FString Candidate = ModelFileNameOrPath.IsEmpty() ? TEXT("ggml-small-q5_1.bin") : ModelFileNameOrPath;
	if (!Candidate.EndsWith(TEXT(".bin"), ESearchCase::IgnoreCase))
	{
		if (!Candidate.StartsWith(TEXT("ggml-"), ESearchCase::IgnoreCase))
		{
			Candidate = FString::Printf(TEXT("ggml-%s.bin"), *Candidate);
		}
		else
		{
			Candidate += TEXT(".bin");
		}
	}

	if (FPaths::IsRelative(Candidate))
	{
		Candidate = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("ScrubbyBoo/VoiceCasting/Models") / Candidate);
	}
	return Candidate;
}

bool FWhisperLocalBackend::EnsureBridgeDllLoaded(FString& OutErrorMessage)
{
	if (BridgeDllHandle && CreateFn && DestroyFn && TranscribeFn)
	{
		return true;
	}

	const FString DllDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Binaries/Win64/VoiceCasting"));
	const FString BridgeDllPath = DllDir / TEXT("ScrubbyWhisperBridge.dll");

	if (!FPaths::FileExists(BridgeDllPath))
	{
		OutErrorMessage = FString::Printf(
			TEXT("Whisper DLL missing at '%s'. Run Tools/SetupWhisper.ps1 to build DLLs and download the model."),
			*BridgeDllPath);
		return false;
	}

	FPlatformProcess::PushDllDirectory(*DllDir);
	BridgeDllHandle = FPlatformProcess::GetDllHandle(*BridgeDllPath);
	FPlatformProcess::PopDllDirectory(*DllDir);

	if (!BridgeDllHandle)
	{
		OutErrorMessage = FString::Printf(TEXT("Failed to load '%s' (missing dependency DLL such as whisper.dll/ggml.dll?)."), *BridgeDllPath);
		return false;
	}

	CreateFn = reinterpret_cast<FWhisperCreateFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_create")));
	DestroyFn = reinterpret_cast<FWhisperDestroyFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_destroy")));
	TranscribeFn = reinterpret_cast<FWhisperTranscribeFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_transcribe")));
	GetVersionFn = reinterpret_cast<FWhisperGetVersionFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_get_version")));
	RequestAbortFn = reinterpret_cast<FWhisperRequestAbortFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_request_abort")));
	HasGpuSupportFn = reinterpret_cast<FWhisperHasGpuSupportFn>(FPlatformProcess::GetDllExport(BridgeDllHandle, TEXT("scrubby_whisper_has_gpu_support")));

	if (!CreateFn || !DestroyFn || !TranscribeFn)
	{
		OutErrorMessage = TEXT("ScrubbyWhisperBridge.dll loaded, but required C exports were not found.");
		UnloadBridgeDll();
		return false;
	}

	return true;
}

void FWhisperLocalBackend::UnloadBridgeDll()
{
	CreateFn = nullptr;
	DestroyFn = nullptr;
	TranscribeFn = nullptr;
	GetVersionFn = nullptr;
	RequestAbortFn = nullptr;
	HasGpuSupportFn = nullptr;

	if (BridgeDllHandle)
	{
		FPlatformProcess::FreeDllHandle(BridgeDllHandle);
		BridgeDllHandle = nullptr;
	}
}

void FWhisperLocalBackend::ProbeCapabilities()
{
	FString IgnoredError;
	EnsureBridgeDllLoaded(IgnoredError);
}

void FWhisperLocalBackend::InitializeAsync(const FString& ModelFileNameOrPath)
{
	{
		FScopeLock Lock(&PendingMutex);
		bHasPendingWindow = false;
		PendingWindow = FPendingWindow();
	}

	const FString ResolvedModelPath = ResolveModelPath(ModelFileNameOrPath);
	const FString ModelNameOnly = FPaths::GetCleanFilename(ResolvedModelPath);

	FString DllError;
	if (!EnsureBridgeDllLoaded(DllError))
	{
		EmitStatusOnGameThread(EVoiceBackendState::NotAvailable, DllError);
		return;
	}

	if (!FPaths::FileExists(ResolvedModelPath))
	{
		const FString MissingModelMsg = FString::Printf(
			TEXT("Whisper model missing at '%s'. Run Tools/SetupWhisper.ps1."),
			*ResolvedModelPath);
		{
			FScopeLock Lock(&MetricsMutex);
			Metrics.ActiveModelName = ModelNameOnly;
		}
		EmitStatusOnGameThread(EVoiceBackendState::NotAvailable, MissingModelMsg);
		return;
	}

	{
		FScopeLock Lock(&MetricsMutex);
		Metrics.ActiveModelName = ModelNameOnly;
	}
	EmitStatusOnGameThread(EVoiceBackendState::Initializing, FString::Printf(TEXT("Loading Whisper model '%s'..."), *ModelNameOnly));

	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> WeakAlive = AliveFlag;
	InferencePipe.Launch(UE_SOURCE_LOCATION, [this, WeakAlive, ResolvedModelPath, ModelNameOnly]()
	{
		if (!WeakAlive->load(std::memory_order_acquire))
		{
			return;
		}

		if (WhisperHandle && DestroyFn)
		{
			DestroyFn(WhisperHandle);
			WhisperHandle = nullptr;
		}

		const double LoadStart = FPlatformTime::Seconds();
		FTCHARToUTF8 PathUtf8(*ResolvedModelPath);
		const bool bRequestGpu = bUseGpu.load(std::memory_order_relaxed) && HasGpuSupport();
		void* NewHandle = CreateFn ? CreateFn(PathUtf8.Get(), bRequestGpu ? 1 : 0) : nullptr;
		const float LoadMs = static_cast<float>((FPlatformTime::Seconds() - LoadStart) * 1000.0);

		if (!WeakAlive->load(std::memory_order_acquire))
		{
			if (NewHandle && DestroyFn)
			{
				DestroyFn(NewHandle);
			}
			return;
		}

		WhisperHandle = NewHandle;
		if (!WhisperHandle)
		{
			EmitStatusOnGameThread(EVoiceBackendState::Error, FString::Printf(TEXT("whisper_init failed for '%s'."), *ModelNameOnly));
			return;
		}

		{
			FScopeLock Lock(&MetricsMutex);
			Metrics.bUsingGpu = bRequestGpu;
		}

		FString VersionInfo = TEXT("whisper.cpp");
		if (GetVersionFn)
		{
			char VersionBuf[128] = {};
			if (GetVersionFn(VersionBuf, sizeof(VersionBuf)) > 0)
			{
				VersionInfo = UTF8_TO_TCHAR(VersionBuf);
			}
		}

		EmitStatusOnGameThread(
			EVoiceBackendState::Ready,
			FString::Printf(TEXT("Ready (%s, loaded '%s' in %.0f ms)"), *VersionInfo, *ModelNameOnly, LoadMs));
	});
}

void FWhisperLocalBackend::Shutdown()
{
	if (AliveFlag.IsValid())
	{
		AliveFlag->store(false, std::memory_order_release);
	}

	{
		FScopeLock Lock(&PendingMutex);
		bHasPendingWindow = false;
		PendingWindow = FPendingWindow();
	}

	// Drain any running pipe task before freeing Whisper context & DLL.
	InferencePipe.WaitUntilEmpty();

	if (WhisperHandle && DestroyFn)
	{
		DestroyFn(WhisperHandle);
		WhisperHandle = nullptr;
	}

	UnloadBridgeDll();

	{
		FScopeLock Lock(&MetricsMutex);
		Metrics.State = EVoiceBackendState::Uninitialized;
		Metrics.StatusMessage = TEXT("Shutdown");
	}
}

void FWhisperLocalBackend::StartSession(const FVoiceSessionParams& SessionParams)
{
	ActiveSession = SessionParams;
	if (ActiveSession.LanguageCode.IsEmpty())
	{
		ActiveSession.LanguageCode = TEXT("en");
	}
	ValidSessionId.store(SessionParams.SessionId, std::memory_order_release);
}

void FWhisperLocalBackend::SubmitAudioWindow(TArray<float>&& Pcm16k, bool bIsFinal, int32 SessionId, int32 SequenceNumber)
{
	if (Pcm16k.Num() == 0 || !IsReady())
	{
		return;
	}

	bool bShouldLaunch = false;
	bool bDroppedOld = false;
	bool bShouldAbortInFlight = false;

	{
		FScopeLock Lock(&PendingMutex);
		if (bHasPendingWindow)
		{
			// Preserve an already-queued final window unless the new request is also final for a newer/same session.
			if (PendingWindow.bIsFinal && !bIsFinal && PendingWindow.SessionId == SessionId)
			{
				bDroppedOld = true;
			}
			else
			{
				PendingWindow.Pcm16k = MoveTemp(Pcm16k);
				PendingWindow.SessionId = SessionId;
				PendingWindow.SequenceNumber = SequenceNumber;
				PendingWindow.bIsFinal = bIsFinal;
				PendingWindow.LanguageCode = ActiveSession.LanguageCode;
				PendingWindow.InitialPrompt = ActiveSession.InitialPrompt;
				bDroppedOld = true;
			}
		}
		else
		{
			PendingWindow.Pcm16k = MoveTemp(Pcm16k);
			PendingWindow.SessionId = SessionId;
			PendingWindow.SequenceNumber = SequenceNumber;
			PendingWindow.bIsFinal = bIsFinal;
			PendingWindow.LanguageCode = ActiveSession.LanguageCode;
			PendingWindow.InitialPrompt = ActiveSession.InitialPrompt;
			bHasPendingWindow = true;
		}

		if (!bWorkerBusy)
		{
			bWorkerBusy = true;
			bShouldLaunch = true;
		}
		else if (bIsFinal)
		{
			// Abort any stale in-flight PARTIAL immediately so FINAL transcribes right away.
			bShouldAbortInFlight = true;
		}
	}

	if (bShouldAbortInFlight && WhisperHandle && RequestAbortFn)
	{
		RequestAbortFn(WhisperHandle);
	}

	if (bDroppedOld)
	{
		FScopeLock MetricsLock(&MetricsMutex);
		Metrics.DroppedWindowCount++;
	}

	if (bShouldLaunch)
	{
		DispatchNextPendingWindow();
	}
}

void FWhisperLocalBackend::CancelSession(int32 SessionId)
{
	if (ValidSessionId.load(std::memory_order_acquire) == SessionId)
	{
		ValidSessionId.store(SessionId + 1, std::memory_order_release);
	}

	bool bShouldAbort = false;
	{
		FScopeLock Lock(&PendingMutex);
		if (bHasPendingWindow && PendingWindow.SessionId == SessionId)
		{
			bHasPendingWindow = false;
			PendingWindow = FPendingWindow();
		}
		bShouldAbort = bWorkerBusy;
	}

	if (bShouldAbort && WhisperHandle && RequestAbortFn)
	{
		RequestAbortFn(WhisperHandle);
	}
}

void FWhisperLocalBackend::SetUseGpu(bool bInUseGpu)
{
	bUseGpu.store(bInUseGpu, std::memory_order_relaxed);
}

bool FWhisperLocalBackend::HasGpuSupport() const
{
	return HasGpuSupportFn != nullptr && HasGpuSupportFn() != 0;
}

bool FWhisperLocalBackend::IsReady() const
{
	FScopeLock Lock(&MetricsMutex);
	return WhisperHandle != nullptr
		&& (Metrics.State == EVoiceBackendState::Ready || Metrics.State == EVoiceBackendState::Busy || Metrics.State == EVoiceBackendState::Degraded);
}

FVoiceBackendMetrics FWhisperLocalBackend::GetMetrics() const
{
	FScopeLock Lock(&MetricsMutex);
	return Metrics;
}

void FWhisperLocalBackend::SetTranscriptCallback(FOnTranscriptResult InCallback)
{
	TranscriptCallback = MoveTemp(InCallback);
}

void FWhisperLocalBackend::SetStatusCallback(FOnBackendStatusChanged InCallback)
{
	StatusCallback = MoveTemp(InCallback);
}

void FWhisperLocalBackend::DispatchNextPendingWindow()
{
	FPendingWindow Job;
	{
		FScopeLock Lock(&PendingMutex);
		if (!bHasPendingWindow)
		{
			bWorkerBusy = false;
			return;
		}
		Job = MoveTemp(PendingWindow);
		PendingWindow = FPendingWindow();
		bHasPendingWindow = false;
	}

	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> WeakAlive = AliveFlag;
	InferencePipe.Launch(UE_SOURCE_LOCATION, [this, WeakAlive, Job = MoveTemp(Job)]() mutable
	{
		if (!WeakAlive->load(std::memory_order_acquire) || !WhisperHandle || !TranscribeFn)
		{
			FScopeLock Lock(&PendingMutex);
			bWorkerBusy = false;
			return;
		}

		// Skip stale jobs cancelled before execution.
		if (Job.SessionId < ValidSessionId.load(std::memory_order_acquire))
		{
			DispatchNextPendingWindow();
			return;
		}

		const double StartSec = FPlatformTime::Seconds();

		FTCHARToUTF8 LangUtf8(*Job.LanguageCode);
		FTCHARToUTF8 PromptUtf8(*Job.InitialPrompt);
		const char* PromptPtr = Job.InitialPrompt.IsEmpty() ? nullptr : PromptUtf8.Get();

		char TextBuf[4096] = {};
		float AvgLogProb = -10.0f;
		float NoSpeechProb = 0.0f;

		const int32 Rc = TranscribeFn(
			WhisperHandle,
			Job.Pcm16k.GetData(),
			Job.Pcm16k.Num(),
			LangUtf8.Get(),
			PromptPtr,
			InferenceThreads.load(std::memory_order_relaxed),
			TextBuf,
			sizeof(TextBuf),
			&AvgLogProb,
			&NoSpeechProb);

		const float ElapsedMs = static_cast<float>((FPlatformTime::Seconds() - StartSec) * 1000.0);
		const float AudioDurationMs = FMath::Max(1.0f, (static_cast<float>(Job.Pcm16k.Num()) / static_cast<float>(ScrubbyVoiceConstants::WhisperSampleRateHz)) * 1000.0f);
		const float Rtf = ElapsedMs / AudioDurationMs;

		{
			FScopeLock MetricsLock(&MetricsMutex);
			Metrics.LastInferenceMs = ElapsedMs;
			Metrics.AvgInferenceMs = (Metrics.AvgInferenceMs <= 0.0f)
				? ElapsedMs
				: FMath::Lerp(Metrics.AvgInferenceMs, ElapsedMs, 0.25f);
			Metrics.RealTimeFactor = Rtf;
		}

		if (Rc == 0 && WeakAlive->load(std::memory_order_acquire))
		{
			FVoiceTranscriptPacket Packet;
			Packet.SessionId = Job.SessionId;
			Packet.SequenceNumber = Job.SequenceNumber;
			Packet.RawText = UTF8_TO_TCHAR(TextBuf);
			Packet.RawText.TrimStartAndEndInline();
			Packet.LanguageCode = Job.LanguageCode;
			Packet.AvgLogProb = AvgLogProb;
			Packet.NoSpeechProb = NoSpeechProb;
			Packet.bIsFinal = Job.bIsFinal;
			Packet.InferenceMs = ElapsedMs;
			Packet.bRejectedAsSilence = (NoSpeechProb > MaxNoSpeechProbThreshold) || IsHallucinatedNoiseText(Packet.RawText);

			AsyncTask(ENamedThreads::GameThread, [this, WeakAlive, Packet = MoveTemp(Packet)]()
			{
				if (!WeakAlive->load(std::memory_order_acquire))
				{
					return;
				}
				if (Packet.SessionId < ValidSessionId.load(std::memory_order_acquire))
				{
					return;
				}
				TranscriptCallback.ExecuteIfBound(Packet);
			});
		}

		// Chain immediately to the newest pending window if one arrived during this inference pass.
		DispatchNextPendingWindow();
	});
}

void FWhisperLocalBackend::EmitStatusOnGameThread(EVoiceBackendState NewState, const FString& Message)
{
	{
		FScopeLock Lock(&MetricsMutex);
		Metrics.State = NewState;
		Metrics.StatusMessage = Message;
	}

	UE_LOG(LogScrubbyVoiceCasting, Log, TEXT("[WhisperLocalBackend] State=%d: %s"), static_cast<int32>(NewState), *Message);

	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> WeakAlive = AliveFlag;
	AsyncTask(ENamedThreads::GameThread, [this, WeakAlive, NewState, Message]()
	{
		if (!WeakAlive->load(std::memory_order_acquire))
		{
			return;
		}
		StatusCallback.ExecuteIfBound(NewState, Message);
	});
}

bool FWhisperLocalBackend::IsHallucinatedNoiseText(const FString& TrimmedText)
{
	if (TrimmedText.IsEmpty())
	{
		return true;
	}

	// Whisper outputs bracketed/parenthesized tokens like "[BLANK_AUDIO]", "[Music]", "(silence)" on empty noise.
	if ((TrimmedText.StartsWith(TEXT("[")) && TrimmedText.EndsWith(TEXT("]")))
		|| (TrimmedText.StartsWith(TEXT("(")) && TrimmedText.EndsWith(TEXT(")"))))
	{
		return true;
	}

	return false;
}
