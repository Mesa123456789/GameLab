// Copyright Epic Games, Inc. All Rights Reserved.
// Minimal ABI-stable C bridge over whisper.cpp for ScrubbyBooGame runtime DLL loading.

#include "whisper.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

namespace
{
	struct FScrubbyWhisperInstance
	{
		whisper_context* Context = nullptr;
		std::mutex Mutex;
		std::atomic<bool> bAbortRequested{ false };
		bool bUsingGpu = false;
	};

	bool BridgeAbortCallback(void* UserData)
	{
		const FScrubbyWhisperInstance* Instance = static_cast<const FScrubbyWhisperInstance*>(UserData);
		return Instance && Instance->bAbortRequested.load(std::memory_order_relaxed);
	}

	void SilentLogCallback(enum ggml_log_level /*Level*/, const char* /*Text*/, void* /*UserData*/)
	{
		// Intentionally suppress whisper.cpp / ggml stdout/stderr spam inside Unreal Editor.
	}

	std::string TrimAsciiWhitespace(const std::string& Input)
	{
		size_t Start = 0;
		while (Start < Input.size() && (Input[Start] == ' ' || Input[Start] == '\t' || Input[Start] == '\r' || Input[Start] == '\n'))
		{
			++Start;
		}
		size_t End = Input.size();
		while (End > Start && (Input[End - 1] == ' ' || Input[End - 1] == '\t' || Input[End - 1] == '\r' || Input[End - 1] == '\n'))
		{
			--End;
		}
		return Input.substr(Start, End - Start);
	}
}

extern "C"
{
	__declspec(dllexport) void* scrubby_whisper_create(const char* model_path_utf8, int use_gpu)
	{
		if (!model_path_utf8 || model_path_utf8[0] == '\0')
		{
			return nullptr;
		}

		static std::once_flag LogInitFlag;
		std::call_once(LogInitFlag, []()
		{
			whisper_log_set(&SilentLogCallback, nullptr);
		});

		whisper_context_params ContextParams = whisper_context_default_params();
		bool bAttemptGpu = (use_gpu != 0);
		ContextParams.use_gpu = bAttemptGpu;
		// whisper.cpp v1.7.6 + ggml-vulkan q5_1 corrupts attention softmax when flash_attn is true, causing token repetition loops.
		ContextParams.flash_attn = false;

		whisper_context* Context = whisper_init_from_file_with_params(model_path_utf8, ContextParams);
		if (!Context && bAttemptGpu)
		{
			// Fallback gracefully to CPU if GPU backend initialization fails.
			bAttemptGpu = false;
			ContextParams.use_gpu = false;
			ContextParams.flash_attn = false;
			Context = whisper_init_from_file_with_params(model_path_utf8, ContextParams);
		}

		if (!Context)
		{
			return nullptr;
		}

		FScrubbyWhisperInstance* Instance = new FScrubbyWhisperInstance();
		Instance->Context = Context;
		Instance->bUsingGpu = bAttemptGpu;
		return static_cast<void*>(Instance);
	}

	__declspec(dllexport) void scrubby_whisper_request_abort(void* handle)
	{
		if (!handle)
		{
			return;
		}
		FScrubbyWhisperInstance* Instance = static_cast<FScrubbyWhisperInstance*>(handle);
		Instance->bAbortRequested.store(true, std::memory_order_relaxed);
	}

	__declspec(dllexport) int scrubby_whisper_has_gpu_support()
	{
#ifdef SCRUBBY_HAS_VULKAN_GPU
		return 1;
#else
		return 0;
#endif
	}

	__declspec(dllexport) void scrubby_whisper_destroy(void* handle)
	{
		if (!handle)
		{
			return;
		}

		FScrubbyWhisperInstance* Instance = static_cast<FScrubbyWhisperInstance*>(handle);
		{
			std::lock_guard<std::mutex> Lock(Instance->Mutex);
			if (Instance->Context)
			{
				whisper_free(Instance->Context);
				Instance->Context = nullptr;
			}
		}
		delete Instance;
	}

	__declspec(dllexport) int scrubby_whisper_transcribe(
		void* handle,
		const float* pcm16k,
		int num_samples,
		const char* language_utf8,
		const char* initial_prompt_utf8,
		int num_threads,
		char* out_text_utf8,
		int out_text_cap,
		float* out_avg_logprob,
		float* out_no_speech_prob)
	{
		if (out_text_utf8 && out_text_cap > 0)
		{
			out_text_utf8[0] = '\0';
		}
		if (out_avg_logprob)
		{
			*out_avg_logprob = -10.0f;
		}
		if (out_no_speech_prob)
		{
			*out_no_speech_prob = 1.0f;
		}

		if (!handle || !pcm16k || num_samples <= 0 || !out_text_utf8 || out_text_cap <= 0)
		{
			return -1;
		}

		FScrubbyWhisperInstance* Instance = static_cast<FScrubbyWhisperInstance*>(handle);
		std::lock_guard<std::mutex> Lock(Instance->Mutex);
		if (!Instance->Context)
		{
			return -2;
		}

		Instance->bAbortRequested.store(false, std::memory_order_relaxed);

		whisper_full_params Params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
		Params.greedy.best_of = 1;
		Params.n_threads = std::max(1, num_threads);
		Params.translate = false;
		Params.no_context = true;
		Params.no_timestamps = true;
		Params.single_segment = true;
		Params.suppress_blank = true;
		Params.suppress_nst = true;
		Params.temperature = 0.0f;
		Params.temperature_inc = 0.2f;
		Params.no_speech_thold = 0.75f;
		Params.entropy_thold = 2.4f;
		Params.logprob_thold = -1.0f;
		Params.max_tokens = 32;
		Params.print_special = false;
		Params.print_progress = false;
		Params.print_realtime = false;
		Params.print_timestamps = false;
		Params.abort_callback = &BridgeAbortCallback;
		Params.abort_callback_user_data = Instance;

		// Dynamically size encoder audio_ctx to match the sliding window (~2.5-3.5s) on both GPU and CPU
		// instead of padding every window to 30s (1500 frames), multiplying throughput with a 448-frame safe floor.
		{
			const double DurationSec = static_cast<double>(num_samples) / 16000.0;
			const int RequiredFrames = static_cast<int>(std::ceil(DurationSec * 50.0)) + 64;
			const int RoundedCtx = ((RequiredFrames + 63) / 64) * 64;
			const int ClampedCtx = std::clamp(RoundedCtx, 448, 1500);
			Params.audio_ctx = (ClampedCtx >= 1500) ? 0 : ClampedCtx;
		}

		if (language_utf8 && language_utf8[0] != '\0')
		{
			Params.language = language_utf8;
			Params.detect_language = false;
		}
		else
		{
			Params.language = "auto";
		}

		if (initial_prompt_utf8 && initial_prompt_utf8[0] != '\0')
		{
			Params.initial_prompt = initial_prompt_utf8;
		}

		const int ResultCode = whisper_full(Instance->Context, Params, pcm16k, num_samples);
		if (ResultCode != 0)
		{
			return ResultCode;
		}

		const int NumSegments = whisper_full_n_segments(Instance->Context);
		std::string CombinedText;
		double SumLogProb = 0.0;
		int TokenCount = 0;
		float MaxNoSpeechProb = 0.0f;
		float SumNoSpeechProb = 0.0f;

		for (int SegIdx = 0; SegIdx < NumSegments; ++SegIdx)
		{
			const char* SegText = whisper_full_get_segment_text(Instance->Context, SegIdx);
			if (SegText && SegText[0] != '\0')
			{
				CombinedText += SegText;
			}

			const float NoSpeechProb = whisper_full_get_segment_no_speech_prob(Instance->Context, SegIdx);
			SumNoSpeechProb += NoSpeechProb;
			MaxNoSpeechProb = std::max(MaxNoSpeechProb, NoSpeechProb);

			const int SegTokens = whisper_full_n_tokens(Instance->Context, SegIdx);
			for (int TokIdx = 0; TokIdx < SegTokens; ++TokIdx)
			{
				const whisper_token_data TokenData = whisper_full_get_token_data(Instance->Context, SegIdx, TokIdx);
				if (std::isfinite(TokenData.plog))
				{
					SumLogProb += static_cast<double>(TokenData.plog);
					++TokenCount;
				}
			}
		}

		const std::string Trimmed = TrimAsciiWhitespace(CombinedText);
		const size_t CopyLen = std::min(Trimmed.size(), static_cast<size_t>(out_text_cap - 1));
		if (CopyLen > 0)
		{
			std::memcpy(out_text_utf8, Trimmed.data(), CopyLen);
		}
		out_text_utf8[CopyLen] = '\0';

		if (out_avg_logprob)
		{
			*out_avg_logprob = (TokenCount > 0) ? static_cast<float>(SumLogProb / static_cast<double>(TokenCount)) : -10.0f;
		}
		if (out_no_speech_prob)
		{
			*out_no_speech_prob = (NumSegments > 0) ? (SumNoSpeechProb / static_cast<float>(NumSegments)) : 1.0f;
		}

		return 0;
	}

	__declspec(dllexport) int scrubby_whisper_get_version(char* out_buf, int buf_cap)
	{
		if (!out_buf || buf_cap <= 0)
		{
			return -1;
		}

		const char* SysInfo = whisper_print_system_info();
		std::string VersionStr = std::string("ScrubbyWhisperBridge/1.0 (") + (SysInfo ? SysInfo : "whisper.cpp") + ")";
		const size_t CopyLen = std::min(VersionStr.size(), static_cast<size_t>(buf_cap - 1));
		std::memcpy(out_buf, VersionStr.data(), CopyLen);
		out_buf[CopyLen] = '\0';
		return static_cast<int>(CopyLen);
	}
}
