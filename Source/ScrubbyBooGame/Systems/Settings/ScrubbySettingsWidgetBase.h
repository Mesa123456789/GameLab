// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Systems/Settings/ScrubbySettingsTypes.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "Types/SlateEnums.h"
#include "ScrubbySettingsWidgetBase.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UPanelWidget;
class UProgressBar;
class UScrubbyKeyBindRowWidgetBase;
class UScrubbySettingsSubsystem;
class USlider;
class UTextBlock;
class UWidgetSwitcher;

/**
 * Abstract UMG base widget for WBP_Settings using BindWidgetOptional.
 * Automatically populates localized dropdowns (LOCTEXT), binds controls, instant-applies
 * settings to UScrubbySettingsSubsystem, and updates optional numeric TextBlock readouts.
 * Designers control all layout, fonts, colors, and animations in UMG with near-zero Graph code.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API UScrubbySettingsWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:
	/** When true, clicking Btn_Close restores FInputModeGameOnly and hides the mouse cursor (use for Pause Menu). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|Settings", meta = (ExposeOnSpawn = "true"))
	bool bRestoreGameInputOnClose = false;

	/** Optional WBP_KeyBindRow subclass spawned into Box_KeyBindings when Enhanced Input User Settings are enabled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Settings")
	TSubclassOf<UScrubbyKeyBindRowWidgetBase> KeyBindRowWidgetClass;

	/** Switcher_Tabs index for the Voice tab (controls when ProgressBar_MicLevel polls amplitude). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ScrubbyBoo|Settings", meta = (ClampMin = "0"))
	int32 VoiceTabIndex = 3;

	/** Switches Switcher_Tabs to TabIndex and notifies BP_OnTabChanged. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void SelectTab(int32 TabIndex);

	/** Pulls current saved values from UScrubbySettingsSubsystem into all bound widgets and readouts. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void RefreshAllSettingsUI();

	/** Rebuilds Box_KeyBindings rows from Enhanced Input User Settings when KeyBindRowWidgetClass is assigned. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void RefreshKeyBindingsUI();

	/** Optional Blueprint hook fired after switching settings tabs (play tab SFX / animations). */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Settings")
	void BP_OnTabChanged(int32 NewTabIndex);

	/** Optional Blueprint hook fired right before closing WBP_Settings via Btn_Close. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Settings")
	void BP_OnCloseRequested();

	/** Optional Blueprint hook fired after RefreshAllSettingsUI updates the widgets. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Settings")
	void BP_OnSettingsRefreshed();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// --- Navigation & Footer (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UWidgetSwitcher> Switcher_Tabs = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_TabDisplay = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_TabAudio = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_TabControls = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_TabVoice = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_TabAccessibility = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_ResetDefaults = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_ResetActiveTab = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_Close = nullptr;

	// --- Display Tab (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_WindowMode = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_Resolution = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_VSync = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_FPSLimit = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_ResScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_ResScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_Quality = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_AutoDetect = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_Gamma = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_Gamma = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_MotionBlur = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_FOV = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_FOV = nullptr;

	// --- Audio Tab (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_Master = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_MasterVol = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_SFX = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_SFXVol = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_Music = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_MusicVol = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_Ambience = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_AmbienceVol = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_VoiceChat = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_VoiceChatVol = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_MuteUnfocused = nullptr;

	// --- Controls Tab (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_MouseSens = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_MouseSens = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_InvertX = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_InvertY = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_SprintMode = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_CrouchMode = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_GrabMode = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_CameraBob = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_CameraBob = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_ShowFPS = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UPanelWidget> Box_KeyBindings = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_ResetKeyBindings = nullptr;

	// --- Voice Tab (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_VoiceMode = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_NoiseGate = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_NoiseGate = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_SelfMute = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UProgressBar> ProgressBar_MicLevel = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_MicDevice = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_ChantLanguage = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_VoiceModel = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_VoiceTier = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_UseGPU = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_StreamerSafe = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_SkillCastMode = nullptr;

	// --- Accessibility Tab (All Optional) ---

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_Subtitles = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_SubScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_SubScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_ShakeScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_ShakeScale = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UCheckBox> Check_ReduceFlashes = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UComboBoxString> Combo_Colorblind = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<USlider> Slider_ColorblindSeverity = nullptr;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_ColorblindSeverity = nullptr;

private:
	void ConfigureSliderRanges() const;
	void PopulateDropdownOptions();
	void BindWidgetEvents();
	void UpdateValueLabels(
		const FScrubbyDisplaySettings& Display,
		const FScrubbyAudioSettings& Audio,
		const FScrubbyControlsSettings& Controls,
		const FScrubbyAccessibilitySettings& Accessibility,
		float NoiseGate) const;
	void ApplyColorblindFromUI();
	void UpdateMicMeteringState();

	UScrubbySettingsSubsystem* GetSettingsSubsystem() const;

	// Tab & Footer handlers
	UFUNCTION() void HandleTabDisplayClicked();
	UFUNCTION() void HandleTabAudioClicked();
	UFUNCTION() void HandleTabControlsClicked();
	UFUNCTION() void HandleTabVoiceClicked();
	UFUNCTION() void HandleTabAccessibilityClicked();
	UFUNCTION() void HandleResetDefaultsClicked();
	UFUNCTION() void HandleResetActiveTabClicked();
	UFUNCTION() void HandleCloseClicked();

	// Display handlers
	UFUNCTION() void HandleWindowModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleResolutionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleVSyncChanged(bool bIsChecked);
	UFUNCTION() void HandleFPSLimitChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleResScaleChanged(float Value);
	UFUNCTION() void HandleQualityChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleAutoDetectClicked();
	UFUNCTION() void HandleGammaChanged(float Value);
	UFUNCTION() void HandleMotionBlurChanged(bool bIsChecked);
	UFUNCTION() void HandleFOVChanged(float Value);

	// Audio handlers
	UFUNCTION() void HandleMasterVolChanged(float Value);
	UFUNCTION() void HandleSFXVolChanged(float Value);
	UFUNCTION() void HandleMusicVolChanged(float Value);
	UFUNCTION() void HandleAmbienceVolChanged(float Value);
	UFUNCTION() void HandleVoiceChatVolChanged(float Value);
	UFUNCTION() void HandleMuteUnfocusedChanged(bool bIsChecked);

	// Controls handlers
	UFUNCTION() void HandleMouseSensChanged(float Value);
	UFUNCTION() void HandleInvertXChanged(bool bIsChecked);
	UFUNCTION() void HandleInvertYChanged(bool bIsChecked);
	UFUNCTION() void HandleSprintModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleCrouchModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleGrabModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleCameraBobChanged(float Value);
	UFUNCTION() void HandleShowFPSChanged(bool bIsChecked);
	UFUNCTION() void HandleResetKeyBindingsClicked();

	// Voice handlers
	UFUNCTION() void HandleVoiceModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleNoiseGateChanged(float Value);
	UFUNCTION() void HandleSelfMuteChanged(bool bIsChecked);
	UFUNCTION() void HandleMicDeviceChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleChantLanguageChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleVoiceModelChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleVoiceTierChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleUseGPUChanged(bool bIsChecked);
	UFUNCTION() void HandleStreamerSafeChanged(bool bIsChecked);
	UFUNCTION() void HandleSkillCastModeChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	// Accessibility handlers
	UFUNCTION() void HandleSubtitlesChanged(bool bIsChecked);
	UFUNCTION() void HandleSubScaleChanged(float Value);
	UFUNCTION() void HandleShakeScaleChanged(float Value);
	UFUNCTION() void HandleReduceFlashesChanged(bool bIsChecked);
	UFUNCTION() void HandleColorblindChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	UFUNCTION() void HandleColorblindSeverityChanged(float Value);

	// Subsystem delegates
	UFUNCTION() void HandleSubsystemSettingsChanged();
	UFUNCTION() void HandleSubsystemKeyBindingsChanged();

	TArray<FScrubbyResolutionOption> CachedResolutions;
	TArray<float> CachedFPSPresets;
	TArray<FVoiceCaptureDeviceEntry> CachedMicDevices;

	bool bIsRefreshingUI = false;
	bool bIsApplyingSelfChange = false;
	bool bMicMeteringRequested = false;
	float SmoothedMicLevel = 0.0f;
};
