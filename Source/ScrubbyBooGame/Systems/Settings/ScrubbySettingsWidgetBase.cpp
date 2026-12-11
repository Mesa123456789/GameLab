// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Settings/ScrubbySettingsWidgetBase.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Systems/Settings/ScrubbyKeyBindRowWidgetBase.h"
#include "Systems/Settings/ScrubbySettingsSubsystem.h"
#include "Templates/UnrealTemplate.h"

#define LOCTEXT_NAMESPACE "ScrubbyBooSettings"

namespace ScrubbySettingsUIHelpers
{
	void ConfigureSlider(USlider* Slider, float MinVal, float MaxVal, float StepSize)
	{
		if (!Slider)
		{
			return;
		}

		Slider->SetMinValue(MinVal);
		Slider->SetMaxValue(MaxVal);
		Slider->SetStepSize(StepSize);
	}

	void SetComboOptions(UComboBoxString* Combo, const TArray<FText>& Labels)
	{
		if (!Combo)
		{
			return;
		}

		Combo->ClearOptions();
		for (const FText& Label : Labels)
		{
			Combo->AddOption(Label.ToString());
		}
	}

	void SetComboStrings(UComboBoxString* Combo, const TArray<FString>& Options)
	{
		if (!Combo)
		{
			return;
		}

		Combo->ClearOptions();
		for (const FString& Option : Options)
		{
			Combo->AddOption(Option);
		}
	}

	void SetPercentLabel(UTextBlock* Label, float Normalized01)
	{
		if (Label)
		{
			Label->SetText(FText::Format(
				LOCTEXT("PercentFormat", "{0}%"),
				FText::AsNumber(FMath::RoundToInt(Normalized01 * 100.0f))));
		}
	}

	void SetPercentDirectLabel(UTextBlock* Label, float Percent0To100)
	{
		if (Label)
		{
			Label->SetText(FText::Format(
				LOCTEXT("PercentFormat", "{0}%"),
				FText::AsNumber(FMath::RoundToInt(Percent0To100))));
		}
	}

	void SetDecimalLabel(UTextBlock* Label, float Value, const TCHAR* Suffix = TEXT(""))
	{
		if (Label)
		{
			Label->SetText(FText::FromString(FString::Printf(TEXT("%.2f%s"), Value, Suffix)));
		}
	}

	void SetIntegerLabel(UTextBlock* Label, float Value, const TCHAR* Suffix = TEXT(""))
	{
		if (Label)
		{
			Label->SetText(FText::FromString(FString::Printf(TEXT("%d%s"), FMath::RoundToInt(Value), Suffix)));
		}
	}
}

void UScrubbySettingsWidgetBase::NativeConstruct()
{
	Super::NativeConstruct();

	ConfigureSliderRanges();
	PopulateDropdownOptions();
	BindWidgetEvents();

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->OnSettingsChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSubsystemSettingsChanged);
		SettingsSub->OnKeyBindingsChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSubsystemKeyBindingsChanged);
	}

	RefreshAllSettingsUI();
	RefreshKeyBindingsUI();
	UpdateMicMeteringState();
}

void UScrubbySettingsWidgetBase::NativeDestruct()
{
	if (bMicMeteringRequested)
	{
		if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
		{
			SettingsSub->SetMicTestMeteringEnabled(false);
		}
		bMicMeteringRequested = false;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->OnSettingsChanged.RemoveDynamic(this, &UScrubbySettingsWidgetBase::HandleSubsystemSettingsChanged);
		SettingsSub->OnKeyBindingsChanged.RemoveDynamic(this, &UScrubbySettingsWidgetBase::HandleSubsystemKeyBindingsChanged);
	}

	Super::NativeDestruct();
}

void UScrubbySettingsWidgetBase::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UpdateMicMeteringState();
	if (!bMicMeteringRequested || !ProgressBar_MicLevel)
	{
		return;
	}

	if (const UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		const float TargetLevel = SettingsSub->GetLocalMicAmplitude();
		const float InterpSpeed = (TargetLevel >= SmoothedMicLevel) ? 24.0f : 10.0f;
		SmoothedMicLevel = FMath::FInterpTo(SmoothedMicLevel, TargetLevel, InDeltaTime, InterpSpeed);
		ProgressBar_MicLevel->SetPercent(SmoothedMicLevel);
	}
}

void UScrubbySettingsWidgetBase::SelectTab(int32 TabIndex)
{
	if (Switcher_Tabs && TabIndex >= 0 && TabIndex < Switcher_Tabs->GetNumWidgets())
	{
		Switcher_Tabs->SetActiveWidgetIndex(TabIndex);
	}

	UpdateMicMeteringState();
	BP_OnTabChanged(TabIndex);
}

void UScrubbySettingsWidgetBase::RefreshAllSettingsUI()
{
	UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem();
	if (!SettingsSub)
	{
		return;
	}

	bIsRefreshingUI = true;

	const FScrubbyDisplaySettings& Display = SettingsSub->GetDisplaySettings();
	const FScrubbyAudioSettings& Audio = SettingsSub->GetAudioSettings();
	const FScrubbyControlsSettings& Controls = SettingsSub->GetControlsSettings();
	const FScrubbyAccessibilitySettings& Accessibility = SettingsSub->GetAccessibilitySettings();
	const float NoiseGate = SettingsSub->GetVoiceNoiseGate();

	// --- Display ---
	if (Combo_WindowMode)
	{
		Combo_WindowMode->SetSelectedIndex(static_cast<int32>(Display.WindowMode));
	}

	if (Combo_Resolution)
	{
		const int32 MatchIdx = CachedResolutions.IndexOfByPredicate([&Display](const FScrubbyResolutionOption& Opt)
		{
			return Opt.Resolution == Display.Resolution;
		});
		if (MatchIdx != INDEX_NONE)
		{
			Combo_Resolution->SetSelectedIndex(MatchIdx);
		}
		else
		{
			Combo_Resolution->SetSelectedOption(FString::Printf(TEXT("%d x %d"), Display.Resolution.X, Display.Resolution.Y));
		}
	}

	if (Check_VSync)
	{
		Check_VSync->SetIsChecked(Display.bVSyncEnabled);
	}

	if (Combo_FPSLimit)
	{
		const int32 FPSIdx = CachedFPSPresets.IndexOfByPredicate([&Display](float Preset)
		{
			return FMath::IsNearlyEqual(Preset, Display.FrameRateLimit, 0.5f);
		});
		if (FPSIdx != INDEX_NONE)
		{
			Combo_FPSLimit->SetSelectedIndex(FPSIdx);
		}
	}

	if (Slider_ResScale)
	{
		Slider_ResScale->SetValue(Display.ResolutionScalePercent);
	}

	if (Combo_Quality)
	{
		Combo_Quality->SetSelectedIndex(static_cast<int32>(Display.OverallQuality));
	}

	if (Slider_Gamma)
	{
		Slider_Gamma->SetValue(Display.DisplayGamma);
	}

	if (Check_MotionBlur)
	{
		Check_MotionBlur->SetIsChecked(Display.bMotionBlurEnabled);
	}

	if (Slider_FOV)
	{
		Slider_FOV->SetValue(Display.FieldOfView);
	}

	// --- Audio ---
	if (Slider_Master) { Slider_Master->SetValue(Audio.MasterVolume); }
	if (Slider_SFX) { Slider_SFX->SetValue(Audio.SFXVolume); }
	if (Slider_Music) { Slider_Music->SetValue(Audio.MusicVolume); }
	if (Slider_Ambience) { Slider_Ambience->SetValue(Audio.AmbienceVolume); }
	if (Slider_VoiceChat) { Slider_VoiceChat->SetValue(Audio.VoiceChatVolume); }
	if (Check_MuteUnfocused) { Check_MuteUnfocused->SetIsChecked(Audio.bMuteWhenUnfocused); }

	// --- Controls ---
	if (Slider_MouseSens) { Slider_MouseSens->SetValue(Controls.MouseSensitivity); }
	if (Check_InvertX) { Check_InvertX->SetIsChecked(Controls.bInvertMouseX); }
	if (Check_InvertY) { Check_InvertY->SetIsChecked(Controls.bInvertMouseY); }
	if (Combo_SprintMode) { Combo_SprintMode->SetSelectedIndex(static_cast<int32>(Controls.SprintMode)); }
	if (Combo_CrouchMode) { Combo_CrouchMode->SetSelectedIndex(static_cast<int32>(Controls.CrouchMode)); }
	if (Combo_GrabMode) { Combo_GrabMode->SetSelectedIndex(static_cast<int32>(Controls.GrabMode)); }
	if (Slider_CameraBob) { Slider_CameraBob->SetValue(Controls.CameraBobScale); }
	if (Check_ShowFPS) { Check_ShowFPS->SetIsChecked(Controls.bShowFpsCounter); }

	// --- Voice ---
	if (Combo_VoiceMode) { Combo_VoiceMode->SetSelectedIndex(static_cast<int32>(SettingsSub->GetVoiceInputMode())); }
	if (Slider_NoiseGate) { Slider_NoiseGate->SetValue(NoiseGate); }
	if (Check_SelfMute) { Check_SelfMute->SetIsChecked(SettingsSub->IsVoiceSelfMuted()); }
	if (Combo_MicDevice) { Combo_MicDevice->SetSelectedOption(SettingsSub->GetActiveMicDeviceName()); }
	if (Combo_ChantLanguage) { Combo_ChantLanguage->SetSelectedOption(SettingsSub->GetPreferredChantLanguageLabel()); }
	if (Combo_VoiceModel) { Combo_VoiceModel->SetSelectedIndex(static_cast<int32>(SettingsSub->GetVoiceModelQuality())); }
	if (Combo_VoiceTier) { Combo_VoiceTier->SetSelectedIndex(static_cast<int32>(SettingsSub->GetVoicePerformanceTier())); }
	if (Check_UseGPU)
	{
		Check_UseGPU->SetIsEnabled(SettingsSub->IsVoiceGpuAccelerationAvailable());
		Check_UseGPU->SetIsChecked(SettingsSub->GetUseVoiceGpuAcceleration());
	}
	if (Check_StreamerSafe) { Check_StreamerSafe->SetIsChecked(SettingsSub->IsStreamerSafeSubtitlesEnabled()); }
	if (Combo_SkillCastMode) { Combo_SkillCastMode->SetSelectedIndex(static_cast<int32>(SettingsSub->GetSkillCastMode())); }

	// --- Accessibility ---
	if (Check_Subtitles) { Check_Subtitles->SetIsChecked(Accessibility.bSubtitlesEnabled); }
	if (Slider_SubScale) { Slider_SubScale->SetValue(Accessibility.SubtitleScale); }
	if (Slider_ShakeScale) { Slider_ShakeScale->SetValue(Accessibility.ScreenShakeScale); }
	if (Check_ReduceFlashes) { Check_ReduceFlashes->SetIsChecked(Accessibility.bReduceFlashes); }
	if (Combo_Colorblind) { Combo_Colorblind->SetSelectedIndex(static_cast<int32>(Accessibility.ColorblindMode)); }
	if (Slider_ColorblindSeverity) { Slider_ColorblindSeverity->SetValue(Accessibility.ColorblindSeverity); }

	UpdateValueLabels(Display, Audio, Controls, Accessibility, NoiseGate);

	bIsRefreshingUI = false;
	BP_OnSettingsRefreshed();
}

void UScrubbySettingsWidgetBase::RefreshKeyBindingsUI()
{
	if (!Box_KeyBindings || !KeyBindRowWidgetClass)
	{
		return;
	}

	Box_KeyBindings->ClearChildren();

	const UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem();
	APlayerController* PC = GetOwningPlayer();
	if (!SettingsSub || !PC || !SettingsSub->IsKeyRebindingAvailable(PC))
	{
		if (Btn_ResetKeyBindings)
		{
			Btn_ResetKeyBindings->SetIsEnabled(false);
		}
		return;
	}

	if (Btn_ResetKeyBindings)
	{
		Btn_ResetKeyBindings->SetIsEnabled(true);
	}

	const TArray<FScrubbyKeyBindingEntry> Entries = SettingsSub->GetRemappableKeyBindings(PC);
	for (const FScrubbyKeyBindingEntry& Entry : Entries)
	{
		UScrubbyKeyBindRowWidgetBase* Row = CreateWidget<UScrubbyKeyBindRowWidgetBase>(PC, KeyBindRowWidgetClass);
		if (Row)
		{
			Row->InitKeyBindingRow(Entry);
			Box_KeyBindings->AddChild(Row);
		}
	}
}

void UScrubbySettingsWidgetBase::ConfigureSliderRanges() const
{
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_ResScale, 50.0f, 100.0f, 5.0f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_Gamma, 1.5f, 3.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_FOV, 70.0f, 110.0f, 1.0f);

	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_Master, 0.0f, 1.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_SFX, 0.0f, 1.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_Music, 0.0f, 1.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_Ambience, 0.0f, 1.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_VoiceChat, 0.0f, 2.0f, 0.05f);

	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_MouseSens, 0.1f, 3.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_CameraBob, 0.0f, 1.0f, 0.05f);

	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_NoiseGate, 0.0f, 0.5f, 0.01f);

	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_SubScale, 0.75f, 1.5f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_ShakeScale, 0.0f, 1.0f, 0.05f);
	ScrubbySettingsUIHelpers::ConfigureSlider(Slider_ColorblindSeverity, 0.0f, 1.0f, 0.05f);
}

void UScrubbySettingsWidgetBase::PopulateDropdownOptions()
{
	bIsRefreshingUI = true;

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_WindowMode, {
		LOCTEXT("WindowMode_Fullscreen", "Fullscreen"),
		LOCTEXT("WindowMode_WindowedFullscreen", "Windowed Fullscreen"),
		LOCTEXT("WindowMode_Windowed", "Windowed")
	});

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_Quality, {
		LOCTEXT("Quality_Low", "Low"),
		LOCTEXT("Quality_Medium", "Medium"),
		LOCTEXT("Quality_High", "High"),
		LOCTEXT("Quality_Epic", "Epic"),
		LOCTEXT("Quality_Custom", "Custom")
	});

	const TArray<FText> HoldToggleOptions = {
		LOCTEXT("InputMode_Hold", "Hold"),
		LOCTEXT("InputMode_Toggle", "Toggle")
	};
	ScrubbySettingsUIHelpers::SetComboOptions(Combo_SprintMode, HoldToggleOptions);
	ScrubbySettingsUIHelpers::SetComboOptions(Combo_CrouchMode, HoldToggleOptions);
	ScrubbySettingsUIHelpers::SetComboOptions(Combo_GrabMode, HoldToggleOptions);

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_VoiceMode, {
		LOCTEXT("VoiceMode_OpenMic", "Open Mic"),
		LOCTEXT("VoiceMode_PushToTalk", "Push To Talk")
	});

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_VoiceTier, {
		LOCTEXT("VoiceTier_Auto", "Auto (Hardware Adaptive)"),
		LOCTEXT("VoiceTier_HighGPU", "High Quality (GPU)"),
		LOCTEXT("VoiceTier_BalancedCPU", "Balanced (CPU)"),
		LOCTEXT("VoiceTier_FastCPU", "Fast (CPU)")
	});

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_VoiceModel, {
		LOCTEXT("VoiceModel_Auto", "Auto"),
		LOCTEXT("VoiceModel_Low", "Low (Fast)"),
		LOCTEXT("VoiceModel_Medium", "Medium (Balanced)"),
		LOCTEXT("VoiceModel_High", "High (Best Accuracy)")
	});

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_SkillCastMode, {
		LOCTEXT("SkillCastMode_Voice", "Voice (Microphone)"),
		LOCTEXT("SkillCastMode_NoMicHold", "Hold to Cast (No Mic)"),
		LOCTEXT("SkillCastMode_NoMicTyped", "Type to Cast (No Mic)")
	});

	ScrubbySettingsUIHelpers::SetComboOptions(Combo_Colorblind, {
		LOCTEXT("Colorblind_Normal", "Normal (Off)"),
		LOCTEXT("Colorblind_Deuteranope", "Deuteranopia"),
		LOCTEXT("Colorblind_Protanope", "Protanopia"),
		LOCTEXT("Colorblind_Tritanope", "Tritanopia")
	});

	CachedFPSPresets = UScrubbySettingsSubsystem::GetFrameRateLimitPresets();
	if (Combo_FPSLimit)
	{
		Combo_FPSLimit->ClearOptions();
		for (float Preset : CachedFPSPresets)
		{
			const FText Label = (Preset <= 0.0f)
				? LOCTEXT("FPS_Unlimited", "Unlimited")
				: FText::AsNumber(FMath::RoundToInt(Preset));
			Combo_FPSLimit->AddOption(Label.ToString());
		}
	}

	if (const UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		CachedResolutions = SettingsSub->GetSupportedResolutions();
		if (Combo_Resolution)
		{
			Combo_Resolution->ClearOptions();
			for (const FScrubbyResolutionOption& Opt : CachedResolutions)
			{
				Combo_Resolution->AddOption(Opt.DisplayLabel);
			}
		}

		CachedMicDevices = SettingsSub->GetAvailableMicDevices();
		if (Combo_MicDevice)
		{
			Combo_MicDevice->ClearOptions();
			for (const FVoiceCaptureDeviceEntry& Device : CachedMicDevices)
			{
				Combo_MicDevice->AddOption(Device.DeviceName);
			}
		}

		ScrubbySettingsUIHelpers::SetComboStrings(Combo_ChantLanguage, SettingsSub->GetSupportedChantLanguageLabels());
	}

	bIsRefreshingUI = false;
}

void UScrubbySettingsWidgetBase::BindWidgetEvents()
{
	// Navigation & Footer
	if (Btn_TabDisplay) { Btn_TabDisplay->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleTabDisplayClicked); }
	if (Btn_TabAudio) { Btn_TabAudio->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleTabAudioClicked); }
	if (Btn_TabControls) { Btn_TabControls->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleTabControlsClicked); }
	if (Btn_TabVoice) { Btn_TabVoice->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleTabVoiceClicked); }
	if (Btn_TabAccessibility) { Btn_TabAccessibility->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleTabAccessibilityClicked); }
	if (Btn_ResetDefaults) { Btn_ResetDefaults->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleResetDefaultsClicked); }
	if (Btn_ResetActiveTab) { Btn_ResetActiveTab->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleResetActiveTabClicked); }
	if (Btn_Close) { Btn_Close->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleCloseClicked); }

	// Display
	if (Combo_WindowMode) { Combo_WindowMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleWindowModeChanged); }
	if (Combo_Resolution) { Combo_Resolution->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleResolutionChanged); }
	if (Check_VSync) { Check_VSync->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleVSyncChanged); }
	if (Combo_FPSLimit) { Combo_FPSLimit->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleFPSLimitChanged); }
	if (Slider_ResScale) { Slider_ResScale->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleResScaleChanged); }
	if (Combo_Quality) { Combo_Quality->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleQualityChanged); }
	if (Btn_AutoDetect) { Btn_AutoDetect->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleAutoDetectClicked); }
	if (Slider_Gamma) { Slider_Gamma->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleGammaChanged); }
	if (Check_MotionBlur) { Check_MotionBlur->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMotionBlurChanged); }
	if (Slider_FOV) { Slider_FOV->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleFOVChanged); }

	// Audio
	if (Slider_Master) { Slider_Master->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMasterVolChanged); }
	if (Slider_SFX) { Slider_SFX->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSFXVolChanged); }
	if (Slider_Music) { Slider_Music->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMusicVolChanged); }
	if (Slider_Ambience) { Slider_Ambience->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleAmbienceVolChanged); }
	if (Slider_VoiceChat) { Slider_VoiceChat->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleVoiceChatVolChanged); }
	if (Check_MuteUnfocused) { Check_MuteUnfocused->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMuteUnfocusedChanged); }

	// Controls
	if (Slider_MouseSens) { Slider_MouseSens->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMouseSensChanged); }
	if (Check_InvertX) { Check_InvertX->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleInvertXChanged); }
	if (Check_InvertY) { Check_InvertY->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleInvertYChanged); }
	if (Combo_SprintMode) { Combo_SprintMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSprintModeChanged); }
	if (Combo_CrouchMode) { Combo_CrouchMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleCrouchModeChanged); }
	if (Combo_GrabMode) { Combo_GrabMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleGrabModeChanged); }
	if (Slider_CameraBob) { Slider_CameraBob->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleCameraBobChanged); }
	if (Check_ShowFPS) { Check_ShowFPS->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleShowFPSChanged); }
	if (Btn_ResetKeyBindings) { Btn_ResetKeyBindings->OnClicked.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleResetKeyBindingsClicked); }

	// Voice
	if (Combo_VoiceMode) { Combo_VoiceMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleVoiceModeChanged); }
	if (Slider_NoiseGate) { Slider_NoiseGate->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleNoiseGateChanged); }
	if (Check_SelfMute) { Check_SelfMute->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSelfMuteChanged); }
	if (Combo_MicDevice) { Combo_MicDevice->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleMicDeviceChanged); }
	if (Combo_ChantLanguage) { Combo_ChantLanguage->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleChantLanguageChanged); }
	if (Combo_VoiceModel) { Combo_VoiceModel->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleVoiceModelChanged); }
	if (Combo_VoiceTier) { Combo_VoiceTier->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleVoiceTierChanged); }
	if (Check_UseGPU) { Check_UseGPU->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleUseGPUChanged); }
	if (Check_StreamerSafe) { Check_StreamerSafe->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleStreamerSafeChanged); }
	if (Combo_SkillCastMode) { Combo_SkillCastMode->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSkillCastModeChanged); }

	// Accessibility
	if (Check_Subtitles) { Check_Subtitles->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSubtitlesChanged); }
	if (Slider_SubScale) { Slider_SubScale->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleSubScaleChanged); }
	if (Slider_ShakeScale) { Slider_ShakeScale->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleShakeScaleChanged); }
	if (Check_ReduceFlashes) { Check_ReduceFlashes->OnCheckStateChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleReduceFlashesChanged); }
	if (Combo_Colorblind) { Combo_Colorblind->OnSelectionChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleColorblindChanged); }
	if (Slider_ColorblindSeverity) { Slider_ColorblindSeverity->OnValueChanged.AddUniqueDynamic(this, &UScrubbySettingsWidgetBase::HandleColorblindSeverityChanged); }
}

void UScrubbySettingsWidgetBase::UpdateValueLabels(
	const FScrubbyDisplaySettings& Display,
	const FScrubbyAudioSettings& Audio,
	const FScrubbyControlsSettings& Controls,
	const FScrubbyAccessibilitySettings& Accessibility,
	float NoiseGate) const
{
	ScrubbySettingsUIHelpers::SetPercentDirectLabel(Txt_ResScale, Display.ResolutionScalePercent);
	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_Gamma, Display.DisplayGamma);
	ScrubbySettingsUIHelpers::SetIntegerLabel(Txt_FOV, Display.FieldOfView, TEXT("\u00B0"));

	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_MasterVol, Audio.MasterVolume);
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_SFXVol, Audio.SFXVolume);
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_MusicVol, Audio.MusicVolume);
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_AmbienceVol, Audio.AmbienceVolume);
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_VoiceChatVol, Audio.VoiceChatVolume);

	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_MouseSens, Controls.MouseSensitivity, TEXT("x"));
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_CameraBob, Controls.CameraBobScale);

	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_NoiseGate, NoiseGate);

	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_SubScale, Accessibility.SubtitleScale, TEXT("x"));
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_ShakeScale, Accessibility.ScreenShakeScale);
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_ColorblindSeverity, Accessibility.ColorblindSeverity);
}

UScrubbySettingsSubsystem* UScrubbySettingsWidgetBase::GetSettingsSubsystem() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UScrubbySettingsSubsystem>() : nullptr;
}

// ============================================================================
// Tab & Footer Handlers
// ============================================================================

void UScrubbySettingsWidgetBase::HandleTabDisplayClicked() { SelectTab(0); }
void UScrubbySettingsWidgetBase::HandleTabAudioClicked() { SelectTab(1); }
void UScrubbySettingsWidgetBase::HandleTabControlsClicked() { SelectTab(2); }
void UScrubbySettingsWidgetBase::HandleTabVoiceClicked() { SelectTab(3); }
void UScrubbySettingsWidgetBase::HandleTabAccessibilityClicked() { SelectTab(4); }

void UScrubbySettingsWidgetBase::HandleResetDefaultsClicked()
{
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->ResetAllSettingsToDefaults(this);
	}
}

void UScrubbySettingsWidgetBase::HandleResetActiveTabClicked()
{
	UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem();
	if (!SettingsSub)
	{
		return;
	}

	const int32 ActiveIdx = Switcher_Tabs ? Switcher_Tabs->GetActiveWidgetIndex() : 0;
	switch (ActiveIdx)
	{
	case 0:
		SettingsSub->ResetDisplaySettingsToDefaults();
		break;
	case 1:
		SettingsSub->ResetAudioSettingsToDefaults(this);
		break;
	case 2:
		SettingsSub->ResetControlsSettingsToDefaults();
		break;
	case 4:
		SettingsSub->ResetAccessibilitySettingsToDefaults();
		break;
	default:
		break;
	}
}

void UScrubbySettingsWidgetBase::HandleCloseClicked()
{
	BP_OnCloseRequested();

	if (bRestoreGameInputOnClose)
	{
		if (APlayerController* PC = GetOwningPlayer())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
	}

	RemoveFromParent();
}

// ============================================================================
// Display Handlers (Instant Apply)
// ============================================================================

void UScrubbySettingsWidgetBase::HandleWindowModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_WindowMode)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_WindowMode->GetSelectedIndex(), 0, 2);
		SettingsSub->SetWindowMode(static_cast<EScrubbyWindowMode>(Idx));
		SettingsSub->ApplyDisplaySettings(false);
		SettingsSub->ConfirmDisplaySettings();
	}
}

void UScrubbySettingsWidgetBase::HandleResolutionChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_Resolution)
	{
		return;
	}

	const int32 Idx = Combo_Resolution->GetSelectedIndex();
	if (!CachedResolutions.IsValidIndex(Idx))
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetScreenResolution(CachedResolutions[Idx].Resolution);
		SettingsSub->ApplyDisplaySettings(false);
		SettingsSub->ConfirmDisplaySettings();
	}
}

void UScrubbySettingsWidgetBase::HandleVSyncChanged(bool bIsChecked)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetVSyncEnabled(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleFPSLimitChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_FPSLimit)
	{
		return;
	}

	const int32 Idx = Combo_FPSLimit->GetSelectedIndex();
	if (!CachedFPSPresets.IsValidIndex(Idx))
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetFrameRateLimit(CachedFPSPresets[Idx]);
	}
}

void UScrubbySettingsWidgetBase::HandleResScaleChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentDirectLabel(Txt_ResScale, Value);
	if (bIsRefreshingUI)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetResolutionScalePercent(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleQualityChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_Quality)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_Quality->GetSelectedIndex(), 0, 4);
		SettingsSub->SetOverallQualityPreset(static_cast<EScrubbyQualityPreset>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleAutoDetectClicked()
{
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->RunHardwareBenchmarkAndApply();
	}
}

void UScrubbySettingsWidgetBase::HandleGammaChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_Gamma, Value);
	if (bIsRefreshingUI)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetDisplayGamma(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleMotionBlurChanged(bool bIsChecked)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMotionBlurEnabled(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleFOVChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetIntegerLabel(Txt_FOV, Value, TEXT("\u00B0"));
	if (bIsRefreshingUI)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetFieldOfView(Value);
	}
}

// ============================================================================
// Audio Handlers
// ============================================================================

void UScrubbySettingsWidgetBase::HandleMasterVolChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_MasterVol, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMasterVolume(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleSFXVolChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_SFXVol, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetSFXVolume(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleMusicVolChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_MusicVol, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMusicVolume(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleAmbienceVolChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_AmbienceVol, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetAmbienceVolume(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleVoiceChatVolChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_VoiceChatVol, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetVoiceChatVolume(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleMuteUnfocusedChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMuteWhenUnfocused(bIsChecked);
	}
}

// ============================================================================
// Controls Handlers
// ============================================================================

void UScrubbySettingsWidgetBase::HandleMouseSensChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_MouseSens, Value, TEXT("x"));
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMouseSensitivity(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleInvertXChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetInvertMouseX(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleInvertYChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetInvertMouseY(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleSprintModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_SprintMode) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_SprintMode->GetSelectedIndex(), 0, 1);
		SettingsSub->SetSprintMode(static_cast<EScrubbyInputToggleMode>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleCrouchModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_CrouchMode) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_CrouchMode->GetSelectedIndex(), 0, 1);
		SettingsSub->SetCrouchMode(static_cast<EScrubbyInputToggleMode>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleGrabModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_GrabMode) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_GrabMode->GetSelectedIndex(), 0, 1);
		SettingsSub->SetGrabMode(static_cast<EScrubbyInputToggleMode>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleCameraBobChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_CameraBob, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetCameraBobScale(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleShowFPSChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetShowFpsCounter(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleResetKeyBindingsClicked()
{
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->ResetAllKeyBindingsToDefault(GetOwningPlayer());
	}
}

// ============================================================================
// Voice Handlers
// ============================================================================

void UScrubbySettingsWidgetBase::HandleVoiceModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_VoiceMode) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_VoiceMode->GetSelectedIndex(), 0, 1);
		SettingsSub->SetVoiceInputMode(static_cast<EScrubbyVoiceInputMode>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleNoiseGateChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_NoiseGate, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetVoiceNoiseGate(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleSelfMuteChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetVoiceSelfMuted(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleMicDeviceChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_MicDevice) { return; }
	const int32 Idx = Combo_MicDevice->GetSelectedIndex();
	if (!CachedMicDevices.IsValidIndex(Idx)) { return; }

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetMicDeviceById(CachedMicDevices[Idx].DeviceId, CachedMicDevices[Idx].DeviceName);
	}
}

void UScrubbySettingsWidgetBase::HandleChantLanguageChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetPreferredChantLanguageByLabel(SelectedItem);
	}
}

void UScrubbySettingsWidgetBase::HandleVoiceModelChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_VoiceModel) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_VoiceModel->GetSelectedIndex(), 0, 3);
		SettingsSub->SetVoiceModelQuality(static_cast<EScrubbyVoiceModelQuality>(Idx));

		if (Check_UseGPU)
		{
			bIsRefreshingUI = true;
			Check_UseGPU->SetIsChecked(SettingsSub->GetUseVoiceGpuAcceleration());
			bIsRefreshingUI = false;
		}
	}
}

void UScrubbySettingsWidgetBase::HandleVoiceTierChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_VoiceTier) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_VoiceTier->GetSelectedIndex(), 0, 3);
		SettingsSub->SetVoicePerformanceTier(static_cast<EVoicePerformanceTier>(Idx));
	}
}

void UScrubbySettingsWidgetBase::HandleUseGPUChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetUseVoiceGpuAcceleration(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleStreamerSafeChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetStreamerSafeSubtitlesEnabled(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleSkillCastModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI || !Combo_SkillCastMode) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		const int32 Idx = FMath::Clamp(Combo_SkillCastMode->GetSelectedIndex(), 0, 2);
		SettingsSub->SetSkillCastMode(static_cast<EVoiceCastInputMode>(Idx));
	}
}

// ============================================================================
// Accessibility Handlers
// ============================================================================

void UScrubbySettingsWidgetBase::HandleSubtitlesChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetSubtitlesEnabled(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleSubScaleChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetDecimalLabel(Txt_SubScale, Value, TEXT("x"));
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetSubtitleScale(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleShakeScaleChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_ShakeScale, Value);
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetScreenShakeScale(Value);
	}
}

void UScrubbySettingsWidgetBase::HandleReduceFlashesChanged(bool bIsChecked)
{
	if (bIsRefreshingUI) { return; }
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
		SettingsSub->SetReduceFlashes(bIsChecked);
	}
}

void UScrubbySettingsWidgetBase::HandleColorblindChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bIsRefreshingUI) { return; }
	ApplyColorblindFromUI();
}

void UScrubbySettingsWidgetBase::HandleColorblindSeverityChanged(float Value)
{
	ScrubbySettingsUIHelpers::SetPercentLabel(Txt_ColorblindSeverity, Value);
	if (bIsRefreshingUI) { return; }
	ApplyColorblindFromUI();
}

void UScrubbySettingsWidgetBase::ApplyColorblindFromUI()
{
	UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem();
	if (!SettingsSub)
	{
		return;
	}

	const int32 ModeIdx = Combo_Colorblind ? FMath::Clamp(Combo_Colorblind->GetSelectedIndex(), 0, 3) : 0;
	const float Severity = Slider_ColorblindSeverity ? Slider_ColorblindSeverity->GetValue() : 1.0f;

	TGuardValue<bool> SelfGuard(bIsApplyingSelfChange, true);
	SettingsSub->SetColorblindMode(static_cast<EScrubbyColorblindMode>(ModeIdx), Severity);
}

void UScrubbySettingsWidgetBase::UpdateMicMeteringState()
{
	const bool bOnVoiceTab = !Switcher_Tabs || (Switcher_Tabs->GetActiveWidgetIndex() == VoiceTabIndex);
	const bool bShouldMeter = (ProgressBar_MicLevel != nullptr) && bOnVoiceTab;
	if (bShouldMeter == bMicMeteringRequested)
	{
		return;
	}

	bMicMeteringRequested = bShouldMeter;
	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->SetMicTestMeteringEnabled(bShouldMeter);
	}

	if (!bShouldMeter)
	{
		SmoothedMicLevel = 0.0f;
		if (ProgressBar_MicLevel)
		{
			ProgressBar_MicLevel->SetPercent(0.0f);
		}
	}
}

// ============================================================================
// Subsystem Delegate Listeners
// ============================================================================

void UScrubbySettingsWidgetBase::HandleSubsystemSettingsChanged()
{
	if (!bIsApplyingSelfChange)
	{
		RefreshAllSettingsUI();
	}
}

void UScrubbySettingsWidgetBase::HandleSubsystemKeyBindingsChanged()
{
	RefreshKeyBindingsUI();
}

#undef LOCTEXT_NAMESPACE
