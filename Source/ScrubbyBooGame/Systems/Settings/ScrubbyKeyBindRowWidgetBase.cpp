// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Settings/ScrubbyKeyBindRowWidgetBase.h"

#include "Components/Button.h"
#include "Components/InputKeySelector.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Systems/Settings/ScrubbySettingsSubsystem.h"

void UScrubbyKeyBindRowWidgetBase::NativeConstruct()
{
	Super::NativeConstruct();

	if (KeySelector)
	{
		KeySelector->OnKeySelected.AddUniqueDynamic(this, &UScrubbyKeyBindRowWidgetBase::HandleKeySelected);
	}

	if (Btn_ResetRow)
	{
		Btn_ResetRow->OnClicked.AddUniqueDynamic(this, &UScrubbyKeyBindRowWidgetBase::HandleResetClicked);
	}

	if (bHasEntry)
	{
		ApplyEntryToWidgets();
	}
}

void UScrubbyKeyBindRowWidgetBase::InitKeyBindingRow(const FScrubbyKeyBindingEntry& InEntry)
{
	CachedEntry = InEntry;
	bHasEntry = true;
	ApplyEntryToWidgets();
}

void UScrubbyKeyBindRowWidgetBase::ApplyEntryToWidgets()
{
	bIsRefreshingUI = true;

	if (Txt_ActionName)
	{
		Txt_ActionName->SetText(CachedEntry.DisplayName);
	}

	if (KeySelector)
	{
		KeySelector->SetSelectedKey(FInputChord(CachedEntry.CurrentKey));
	}

	if (Btn_ResetRow)
	{
		Btn_ResetRow->SetIsEnabled(CachedEntry.bIsCustomized);
	}

	bIsRefreshingUI = false;
	BP_OnKeyBindingUpdated(CachedEntry);
}

UScrubbySettingsSubsystem* UScrubbyKeyBindRowWidgetBase::GetSettingsSubsystem() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UScrubbySettingsSubsystem>() : nullptr;
}

void UScrubbyKeyBindRowWidgetBase::HandleKeySelected(FInputChord SelectedKey)
{
	if (bIsRefreshingUI || !bHasEntry || !SelectedKey.Key.IsValid())
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		FString FailureReason;
		if (!SettingsSub->RemapKeyBinding(GetOwningPlayer(), CachedEntry.MappingName, CachedEntry.Slot, SelectedKey.Key, FailureReason))
		{
			UE_LOG(LogScrubbySettings, Warning, TEXT("Failed to remap '%s': %s"), *CachedEntry.MappingName.ToString(), *FailureReason);
			ApplyEntryToWidgets();
		}
	}
}

void UScrubbyKeyBindRowWidgetBase::HandleResetClicked()
{
	if (!bHasEntry)
	{
		return;
	}

	if (UScrubbySettingsSubsystem* SettingsSub = GetSettingsSubsystem())
	{
		SettingsSub->ResetKeyBindingToDefault(GetOwningPlayer(), CachedEntry.MappingName, CachedEntry.Slot);
	}
}
