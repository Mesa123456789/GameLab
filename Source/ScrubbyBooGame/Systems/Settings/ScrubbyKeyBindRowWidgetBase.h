// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Commands/InputChord.h"
#include "Systems/Settings/ScrubbySettingsTypes.h"
#include "ScrubbyKeyBindRowWidgetBase.generated.h"

class UButton;
class UInputKeySelector;
class UScrubbySettingsSubsystem;
class UTextBlock;

/**
 * Abstract UMG row base for a single Enhanced Input player-mappable key binding.
 * Subclass into WBP_KeyBindRow with optional widgets: Txt_ActionName, KeySelector, Btn_ResetRow.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API UScrubbyKeyBindRowWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Populates this row with key binding metadata from UScrubbySettingsSubsystem::GetRemappableKeyBindings. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|Settings")
	void InitKeyBindingRow(const FScrubbyKeyBindingEntry& InEntry);

	/** Returns the binding entry currently represented by this row. */
	UFUNCTION(BlueprintPure, Category = "ScrubbyBoo|Settings")
	const FScrubbyKeyBindingEntry& GetKeyBindingEntry() const { return CachedEntry; }

	/** Optional Blueprint cosmetic hook fired whenever the row updates its key binding display. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|Settings")
	void BP_OnKeyBindingUpdated(const FScrubbyKeyBindingEntry& Entry);

protected:
	virtual void NativeConstruct() override;

	/** Optional action label text block. */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UTextBlock> Txt_ActionName = nullptr;

	/** Optional key selector widget bound to this row's slot. */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UInputKeySelector> KeySelector = nullptr;

	/** Optional reset-to-default button for this single binding row. */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|Settings")
	TObjectPtr<UButton> Btn_ResetRow = nullptr;

private:
	void ApplyEntryToWidgets();
	UScrubbySettingsSubsystem* GetSettingsSubsystem() const;

	UFUNCTION()
	void HandleKeySelected(FInputChord SelectedKey);

	UFUNCTION()
	void HandleResetClicked();

	FScrubbyKeyBindingEntry CachedEntry;
	bool bHasEntry = false;
	bool bIsRefreshingUI = false;
};
