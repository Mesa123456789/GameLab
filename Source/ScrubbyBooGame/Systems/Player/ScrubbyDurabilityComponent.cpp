// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Player/ScrubbyDurabilityComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Mission/ScrubbyMissionGameMode.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatComponent.h"

UScrubbyDurabilityComponent::UScrubbyDurabilityComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyDurabilityComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyDurabilityComponent, MaxDurability);
	DOREPLIFETIME(UScrubbyDurabilityComponent, CurrentDurability);
	DOREPLIFETIME(UScrubbyDurabilityComponent, bIsSoulDetached);
}

void UScrubbyDurabilityComponent::BeginPlay()
{
	Super::BeginPlay();

	LastBroadcastDurability = CurrentDurability;

	if (HasOwnerAuthority())
	{
		CurrentDurability = FMath::Max(1, MaxDurability);
		LastBroadcastDurability = CurrentDurability;

		if (AActor* OwnerActor = GetOwner())
		{
			OwnerActor->OnTakeAnyDamage.AddUniqueDynamic(this, &UScrubbyDurabilityComponent::HandleOwnerTakeAnyDamage);
		}

		SyncMissionStateAndSideEffects(false);
	}
}

bool UScrubbyDurabilityComponent::ServerApplyDurabilityLoss(int32 Steps, AActor* /*DamageCauser*/)
{
	if (!HasOwnerAuthority() || bIsSoulDetached || Steps <= 0)
	{
		return false;
	}

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (DamageImmunityDuration > 0.0f && LastDamageServerTime >= 0.0 && (Now - LastDamageServerTime) < static_cast<double>(DamageImmunityDuration))
	{
		return false;
	}

	LastDamageServerTime = Now;

	const int32 NewDurability = FMath::Clamp(CurrentDurability - Steps, 0, MaxDurability);
	if (NewDurability == CurrentDurability)
	{
		return false;
	}

	CurrentDurability = NewDurability;
	OnRep_CurrentDurability();

	bool bJustSoulDetached = false;
	if (CurrentDurability <= 0 && !bIsSoulDetached)
	{
		bIsSoulDetached = true;
		bJustSoulDetached = true;
		OnRep_IsSoulDetached();
	}

	SyncMissionStateAndSideEffects(bJustSoulDetached);
	return true;
}

bool UScrubbyDurabilityComponent::ServerForceSoulDetached(AActor* /*DamageCauser*/)
{
	if (!HasOwnerAuthority() || bIsSoulDetached)
	{
		return false;
	}

	if (CurrentDurability != 0)
	{
		CurrentDurability = 0;
		OnRep_CurrentDurability();
	}

	bIsSoulDetached = true;
	OnRep_IsSoulDetached();

	SyncMissionStateAndSideEffects(true);
	return true;
}

bool UScrubbyDurabilityComponent::ServerRevivePlayer(int32 RestoredDurability)
{
	if (!HasOwnerAuthority() || !bIsSoulDetached)
	{
		return false;
	}

	bIsSoulDetached = false;
	OnRep_IsSoulDetached();

	CurrentDurability = FMath::Clamp(RestoredDurability, 1, FMath::Max(1, MaxDurability));
	OnRep_CurrentDurability();

	SyncMissionStateAndSideEffects(false);
	return true;
}

void UScrubbyDurabilityComponent::ServerResetDurability()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	const bool bWasDetached = bIsSoulDetached;
	bIsSoulDetached = false;
	if (bWasDetached)
	{
		OnRep_IsSoulDetached();
	}

	CurrentDurability = FMath::Max(1, MaxDurability);
	OnRep_CurrentDurability();

	SyncMissionStateAndSideEffects(false);
}

float UScrubbyDurabilityComponent::GetDurabilityRatio() const
{
	if (MaxDurability <= 0)
	{
		return 0.0f;
	}

	return FMath::Clamp(static_cast<float>(CurrentDurability) / static_cast<float>(MaxDurability), 0.0f, 1.0f);
}

void UScrubbyDurabilityComponent::OnRep_CurrentDurability()
{
	const int32 Delta = CurrentDurability - LastBroadcastDurability;
	LastBroadcastDurability = CurrentDurability;
	OnDurabilityChanged.Broadcast(CurrentDurability, MaxDurability, Delta);
}

void UScrubbyDurabilityComponent::OnRep_IsSoulDetached()
{
	OnSoulDetachedChanged.Broadcast(bIsSoulDetached);
}

void UScrubbyDurabilityComponent::HandleOwnerTakeAnyDamage(
	AActor* /*DamagedActor*/,
	float Damage,
	const UDamageType* /*DamageType*/,
	AController* /*InstigatedBy*/,
	AActor* DamageCauser)
{
	if (!HasOwnerAuthority() || Damage <= 0.0f)
	{
		return;
	}

	int32 Steps = 1;
	if (Damage <= static_cast<float>(MaxDurability) + KINDA_SMALL_NUMBER)
	{
		Steps = FMath::Max(1, FMath::RoundToInt(Damage));
	}
	else
	{
		Steps = FMath::Clamp(FMath::CeilToInt(Damage / FMath::Max(LegacyDamagePerStep, 1.0f)), 1, MaxDurability);
	}

	ServerApplyDurabilityLoss(Steps, DamageCauser);
}

bool UScrubbyDurabilityComponent::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}

void UScrubbyDurabilityComponent::SyncMissionStateAndSideEffects(bool bJustBecameSoulDetached)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	AController* OwnerController = OwnerPawn ? OwnerPawn->GetController() : nullptr;

	if (bJustBecameSoulDetached && bDropHeldItemsOnSoulDetached && OwnerActor)
	{
		if (UScrubbyGrabSyncComponent* GrabComp = OwnerActor->FindComponentByClass<UScrubbyGrabSyncComponent>())
		{
			GrabComp->ForceDropAll();
		}
	}

	if (bAutoSyncVoiceChatDeadChannel && OwnerActor)
	{
		if (UScrubbyVoiceChatComponent* VoiceComp = OwnerActor->FindComponentByClass<UScrubbyVoiceChatComponent>())
		{
			VoiceComp->ServerSetPlayerDead(bIsSoulDetached);
		}
	}

	if (OwnerPawn)
	{
		if (AScrubbyMissionPlayerState* MissionPS = OwnerPawn->GetPlayerState<AScrubbyMissionPlayerState>())
		{
			MissionPS->ServerSetDurability(CurrentDurability, MaxDurability);
			MissionPS->ServerSetSoulDetached(bIsSoulDetached);
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (AScrubbyMissionGameMode* MissionGM = World->GetAuthGameMode<AScrubbyMissionGameMode>())
		{
			MissionGM->NotifyPlayerSoulDetachedChanged(OwnerController, bIsSoulDetached);
		}
	}
}
