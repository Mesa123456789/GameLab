// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Systems/VoiceCasting/Recognition/VoiceRecognizerBackend.h"
#include "Tasks/Pipe.h"
#include <atomic>

/**
 * Local whisper.cpp backend using dynamic DLL loading (ScrubbyWhisperBridge.dll)
 * and a serialized UE::Tasks::FPipe worker with latest-wins window coalescing.
 */
class SCRUBBYBOOGAME_API FWhisperLocalBackend : public IVoiceRecognizerBackend
{
public:
	FWhisperLocalBackend();
	virtual ~FWhisperLocalBackend() override;

	virtual void InitializeAsync(const FString& ModelFileNameOrPath) override;
	virtual void ProbeCapabilities() override;
	virtual void Shutdown() override;
	virtual void StartSession(const FVoiceSessionParams& SessionParams) override;
	virtual void SubmitAudioWindow(TArray<float>&& Pcm16k, bool bIsFinal, int32 SessionId, int32 SequenceNumber) override;
	virtual void CancelSession(int32 SessionId) override;
	virtual bool IsReady() const override;
	virtual void SetUseGpu(bool bInUseGpu) override;
	virtual bool HasGpuSupport() const override;
	virtual EVoiceBackendType GetBackendType() const override { return EVoiceBackendType::LocalWhisper; }
	virtual FVoiceBackendMetrics GetMetrics() const override;
	virtual void SetTranscriptCallback(FOnTranscriptResult InCallback) override;
	virtual void SetStatusCallback(FOnBackendStatusChanged InCallback) override;

	/** Resolves default model filename into an absolute path under Content/ScrubbyBoo/VoiceCasting/Models/. */
	static FString ResolveModelPath(const FString& ModelFileNameOrPath);

private:
	using FWhisperCreateFn = void* (*)(const char* ModelPathUtf8, int UseGpu);
	using FWhisperDestroyFn = void (*)(void* Handle);
	using FWhisperTranscribeFn = int (*)(
		void* Handle,
		const float* Pcm16k,
		int NumSamples,
		const char* LanguageUtf8,
		const char* InitialPromptUtf8,
		int NumThreads,
		char* OutTextUtf8,
		int OutTextCap,
		float* OutAvgLogProb,
		float* OutNoSpeechProb);
	using FWhisperGetVersionFn = int (*)(char* OutBuf, int BufCap);
	using FWhisperRequestAbortFn = void (*)(void* Handle);
	using FWhisperHasGpuSupportFn = int (*)();

	struct FPendingWindow
	{
		TArray<float> Pcm16k;
		int32 SessionId = 0;
		int32 SequenceNumber = 0;
		bool bIsFinal = false;
		FString LanguageCode;
		FString InitialPrompt;
	};

	bool EnsureBridgeDllLoaded(FString& OutErrorMessage);
	void UnloadBridgeDll();
	void DispatchNextPendingWindow();
	void EmitStatusOnGameThread(EVoiceBackendState NewState, const FString& Message);
	static bool IsHallucinatedNoiseText(const FString& TrimmedText);

	void* BridgeDllHandle = nullptr;
	FWhisperCreateFn CreateFn = nullptr;
	FWhisperDestroyFn DestroyFn = nullptr;
	FWhisperTranscribeFn TranscribeFn = nullptr;
	FWhisperGetVersionFn GetVersionFn = nullptr;
	FWhisperRequestAbortFn RequestAbortFn = nullptr;
	FWhisperHasGpuSupportFn HasGpuSupportFn = nullptr;

	void* WhisperHandle = nullptr;
	UE::Tasks::FPipe InferencePipe{ UE_SOURCE_LOCATION };
	TSharedPtr<std::atomic<bool>, ESPMode::ThreadSafe> AliveFlag;

	mutable FCriticalSection PendingMutex;
	bool bHasPendingWindow = false;
	FPendingWindow PendingWindow;
	bool bWorkerBusy = false;

	mutable FCriticalSection MetricsMutex;
	FVoiceBackendMetrics Metrics;

	FVoiceSessionParams ActiveSession;
	std::atomic<int32> ValidSessionId{ 0 };
	std::atomic<int32> InferenceThreads{ 4 };
	std::atomic<bool> bUseGpu{ true };

	FOnTranscriptResult TranscriptCallback;
	FOnBackendStatusChanged StatusCallback;
};
