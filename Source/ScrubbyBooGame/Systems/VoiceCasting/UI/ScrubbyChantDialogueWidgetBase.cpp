// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/UI/ScrubbyChantDialogueWidgetBase.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"
#include "TimerManager.h"

void UScrubbyChantDialogueWidgetBase::NativeConstruct()
{
	Super::NativeConstruct();

	if (bAutoManageVisibility && !BoundVoiceCasting.IsValid())
	{
		bLastVisibleState = false;
		UWidget* VisTarget = Panel_DialogueRoot ? Panel_DialogueRoot.Get() : this;
		VisTarget->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (bAutoBindToOwningPawn && !BoundVoiceCasting.IsValid())
	{
		TryBindToOwningPawn();
		if (!BoundVoiceCasting.IsValid())
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					PawnRetryTimerHandle,
					this,
					&UScrubbyChantDialogueWidgetBase::TryBindToOwningPawn,
					0.25f,
					true);
			}
		}
	}
}

void UScrubbyChantDialogueWidgetBase::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PawnRetryTimerHandle);
	}

	UnbindFromVoiceCastingComponent();
	LineTextWidgets.Reset();

	Super::NativeDestruct();
}

void UScrubbyChantDialogueWidgetBase::TryBindToOwningPawn()
{
	APawn* OwningPawn = GetOwningPlayerPawn();
	if (!OwningPawn)
	{
		return;
	}

	if (UVoiceCastingComponent* VoiceComp = OwningPawn->FindComponentByClass<UVoiceCastingComponent>())
	{
		BindToVoiceCastingComponent(VoiceComp);
	}
}

void UScrubbyChantDialogueWidgetBase::BindToVoiceCastingComponent(UVoiceCastingComponent* InVoiceCastingComp)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PawnRetryTimerHandle);
	}

	if (BoundVoiceCasting.Get() == InVoiceCastingComp)
	{
		if (InVoiceCastingComp)
		{
			const TArray<FVoiceChantDialogueLine> Lines = InVoiceCastingComp->GetActiveChantDialogueLines();
			int32 ActiveIdx = INDEX_NONE;
			for (const FVoiceChantDialogueLine& Entry : Lines)
			{
				if (Entry.State == EVoiceChantLineState::Active)
				{
					ActiveIdx = Entry.LineIndex;
					break;
				}
			}
			RefreshDialogueLines(Lines, ActiveIdx);
		}
		return;
	}

	UnbindFromVoiceCastingComponent();

	if (!IsValid(InVoiceCastingComp))
	{
		return;
	}

	BoundVoiceCasting = InVoiceCastingComp;
	InVoiceCastingComp->OnChantDialogueLinesUpdated.AddUniqueDynamic(this, &UScrubbyChantDialogueWidgetBase::HandleDialogueLinesUpdated);

	const TArray<FVoiceChantDialogueLine> InitialLines = InVoiceCastingComp->GetActiveChantDialogueLines();
	int32 ActiveIdx = INDEX_NONE;
	for (const FVoiceChantDialogueLine& Entry : InitialLines)
	{
		if (Entry.State == EVoiceChantLineState::Active)
		{
			ActiveIdx = Entry.LineIndex;
			break;
		}
	}
	RefreshDialogueLines(InitialLines, ActiveIdx);
}

void UScrubbyChantDialogueWidgetBase::UnbindFromVoiceCastingComponent()
{
	if (UVoiceCastingComponent* PrevComp = BoundVoiceCasting.Get())
	{
		PrevComp->OnChantDialogueLinesUpdated.RemoveDynamic(this, &UScrubbyChantDialogueWidgetBase::HandleDialogueLinesUpdated);
	}
	BoundVoiceCasting.Reset();
}

void UScrubbyChantDialogueWidgetBase::HandleDialogueLinesUpdated(const TArray<FVoiceChantDialogueLine>& DialogueLines, int32 ActiveLineIndex, int32 CurrentTier)
{
	RefreshDialogueLines(DialogueLines, ActiveLineIndex);
}

void UScrubbyChantDialogueWidgetBase::RefreshDialogueLines(const TArray<FVoiceChantDialogueLine>& Lines, int32 ActiveLineIndex)
{
	const bool bHasLines = !Lines.IsEmpty();

	if (bAutoManageVisibility)
	{
		UWidget* VisTarget = Panel_DialogueRoot ? Panel_DialogueRoot.Get() : this;
		VisTarget->SetVisibility(bHasLines ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (bHasLines != bLastVisibleState)
		{
			bLastVisibleState = bHasLines;
			BP_OnChantVisibilityChanged(bHasLines);
		}
	}

	if (Box_DialogueLines)
	{
		bool bNeedsRebuild = (LineTextWidgets.Num() != Lines.Num());
		if (!bNeedsRebuild)
		{
			for (const TObjectPtr<UTextBlock>& Existing : LineTextWidgets)
			{
				if (!IsValid(Existing))
				{
					bNeedsRebuild = true;
					break;
				}
			}
		}

		if (bNeedsRebuild)
		{
			Box_DialogueLines->ClearChildren();
			LineTextWidgets.Reset(Lines.Num());

			for (int32 Idx = 0; Idx < Lines.Num(); ++Idx)
			{
				UTextBlock* RowText = WidgetTree
					? WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass())
					: NewObject<UTextBlock>(this);
				if (RowText)
				{
					if (UVerticalBoxSlot* BoxSlot = Box_DialogueLines->AddChildToVerticalBox(RowText))
					{
						BoxSlot->SetPadding(LinePadding);
						BoxSlot->SetHorizontalAlignment(HAlign_Fill);
					}
					LineTextWidgets.Add(RowText);
				}
			}
		}

		for (int32 Idx = 0; Idx < Lines.Num(); ++Idx)
		{
			if (!LineTextWidgets.IsValidIndex(Idx) || !IsValid(LineTextWidgets[Idx]))
			{
				continue;
			}

			const FVoiceChantDialogueLine& Entry = Lines[Idx];
			UTextBlock* RowText = LineTextWidgets[Idx].Get();
			const bool bIsActive = (Entry.State == EVoiceChantLineState::Active);

			const FString& Prefix = bIsActive ? ActiveLinePrefix : InactiveLinePrefix;
			RowText->SetText(FText::FromString(Prefix + Entry.LineText));

			FLinearColor TargetColor = UpcomingLineColor;
			if (Entry.State == EVoiceChantLineState::Active)
			{
				TargetColor = ActiveLineColor;
			}
			else if (Entry.State == EVoiceChantLineState::Completed)
			{
				TargetColor = CompletedLineColor;
			}
			RowText->SetColorAndOpacity(FSlateColor(TargetColor));

			FSlateFontInfo EffectiveFont = (LineFont.FontObject != nullptr) ? LineFont : RowText->GetFont();
			EffectiveFont.Size = bIsActive ? ActiveLineFontSize : InactiveLineFontSize;
			RowText->SetFont(EffectiveFont);

			RowText->SetJustification(LineJustification);
			RowText->SetAutoWrapText(bAutoWrapLines);
		}
	}

	BP_OnDialogueLinesUpdated(Lines, ActiveLineIndex);
}
