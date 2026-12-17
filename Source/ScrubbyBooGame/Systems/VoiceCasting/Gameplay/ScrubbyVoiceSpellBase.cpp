// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceCasting/Gameplay/ScrubbyVoiceSpellBase.h"

#include "Net/UnrealNetwork.h"

AScrubbyVoiceSpellBase::AScrubbyVoiceSpellBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = false;
}

void AScrubbyVoiceSpellBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AScrubbyVoiceSpellBase, CastContext, COND_InitialOnly);
}

void AScrubbyVoiceSpellBase::InitializeSpell(const FVoiceSpellCastContext& InContext)
{
	if (!HasAuthority())
	{
		return;
	}

	CastContext = InContext;
	if (DefaultLifeSpan > 0.0f)
	{
		SetLifeSpan(DefaultLifeSpan);
	}

	// Listen-server parity: explicitly invoke OnRep on server right after mutating replicated state.
	OnRep_CastContext();

	Execute_ExecuteVoiceSpell(this, CastContext);
}

void AScrubbyVoiceSpellBase::ExecuteVoiceSpell_Implementation(const FVoiceSpellCastContext& InContext)
{
	if (HasAuthority())
	{
		BP_OnSpellExecutedServer(InContext);
	}
}

void AScrubbyVoiceSpellBase::OnRep_CastContext()
{
	if (!bHasDispatchedInitializedHook)
	{
		bHasDispatchedInitializedHook = true;
		BP_OnSpellInitialized(CastContext);
	}
}
