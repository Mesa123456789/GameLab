// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Text/TextLayout.h"
#include "Layout/Margin.h"
#include "Systems/VoiceCasting/VoiceCastingTypes.h"
#include "ScrubbyChantDialogueWidgetBase.generated.h"

class UTextBlock;
class UVerticalBox;
class UVoiceCastingComponent;
class UWidget;

/**
 * Reusable BindWidgetOptional UMG base for displaying the full multi-line chant dialogue
 * and highlighting whichever line the player should speak next (Completed / Active / Upcoming).
 *
 * Subclass this in Blueprint (e.g. WBP_ChantDialogue), add a VerticalBox named `Box_DialogueLines`
 * (and optional container `Panel_DialogueRoot`), assign `Font_ScrubbyBoo_Multilingual` in `LineFont`,
 * and drop it into WBP_MatchHUD with zero Blueprint graph wiring required.
 */
UCLASS(Abstract, Blueprintable)
class SCRUBBYBOOGAME_API UScrubbyChantDialogueWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Font used for every dialogue row (assign Font_ScrubbyBoo_Multilingual for EN/TH/JA support). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FSlateFontInfo LineFont;

	/** Text color & opacity for the currently active line the player should speak right now. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FLinearColor ActiveLineColor = FLinearColor(1.0f, 0.92f, 0.55f, 1.0f);

	/** Text color & opacity for lines already spoken earlier in the chant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FLinearColor CompletedLineColor = FLinearColor(0.65f, 0.85f, 0.70f, 0.45f);

	/** Text color & opacity for upcoming lines later in the chant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FLinearColor UpcomingLineColor = FLinearColor(0.95f, 0.95f, 0.95f, 0.65f);

	/** Font size (pt) applied to the active line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI", meta = (ClampMin = "8", ClampMax = "96"))
	int32 ActiveLineFontSize = 28;

	/** Font size (pt) applied to Completed and Upcoming lines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI", meta = (ClampMin = "8", ClampMax = "96"))
	int32 InactiveLineFontSize = 22;

	/** Optional prefix prepended to the active line (e.g. "> "). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FString ActiveLinePrefix = TEXT("> ");

	/** Optional prefix prepended to inactive lines for clean alignment (e.g. "  "). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FString InactiveLinePrefix = TEXT("  ");

	/** Padding applied around each generated dialogue line row inside Box_DialogueLines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	FMargin LinePadding = FMargin(0.0f, 4.0f);

	/** Horizontal alignment applied to each generated dialogue line row. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	TEnumAsByte<ETextJustify::Type> LineJustification = ETextJustify::Center;

	/** When true, wraps long lines automatically inside Box_DialogueLines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	bool bAutoWrapLines = true;

	/** When true, shows Panel_DialogueRoot (or this widget) while chanting and collapses it when idle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	bool bAutoManageVisibility = true;

	/** When true, automatically binds to the owning player pawn's UVoiceCastingComponent on construct. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ScrubbyBoo|VoiceCasting|UI")
	bool bAutoBindToOwningPawn = true;

	/** Explicitly binds this widget to InVoiceCastingComp and syncs any active chant lines. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting|UI")
	void BindToVoiceCastingComponent(UVoiceCastingComponent* InVoiceCastingComp);

	/** Unbinds from the currently tracked UVoiceCastingComponent. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting|UI")
	void UnbindFromVoiceCastingComponent();

	/** Populates and highlights Box_DialogueLines from the supplied full-dialogue array. */
	UFUNCTION(BlueprintCallable, Category = "ScrubbyBoo|VoiceCasting|UI")
	void RefreshDialogueLines(const TArray<FVoiceChantDialogueLine>& Lines, int32 ActiveLineIndex);

	/** Optional Blueprint hook fired after Box_DialogueLines rows have been updated. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceCasting|UI")
	void BP_OnDialogueLinesUpdated(const TArray<FVoiceChantDialogueLine>& Lines, int32 ActiveLineIndex);

	/** Optional Blueprint hook fired when chant dialogue visibility transitions between active and idle. */
	UFUNCTION(BlueprintImplementableEvent, Category = "ScrubbyBoo|VoiceCasting|UI")
	void BP_OnChantVisibilityChanged(bool bIsChanting);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Vertical box automatically populated with one UTextBlock per dialogue line. */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|VoiceCasting|UI")
	TObjectPtr<UVerticalBox> Box_DialogueLines = nullptr;

	/** Optional root panel toggled Visible/Collapsed automatically when bAutoManageVisibility is true. */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "ScrubbyBoo|VoiceCasting|UI")
	TObjectPtr<UWidget> Panel_DialogueRoot = nullptr;

private:
	UFUNCTION()
	void HandleDialogueLinesUpdated(const TArray<FVoiceChantDialogueLine>& DialogueLines, int32 ActiveLineIndex, int32 CurrentTier);

	void TryBindToOwningPawn();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> LineTextWidgets;

	TWeakObjectPtr<UVoiceCastingComponent> BoundVoiceCasting;
	FTimerHandle PawnRetryTimerHandle;
	bool bLastVisibleState = false;
};
