// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyDownedBodyBase.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Mission/ScrubbyMissionPlayerState.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyRitualItemBase.h"

AScrubbyDownedBodyBase::AScrubbyDownedBodyBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	SetRootComponent(BodyMesh);
	BodyMesh->SetSimulatePhysics(true);

	RevivalTrigger = CreateDefaultSubobject<USphereComponent>(TEXT("RevivalTrigger"));
	RevivalTrigger->SetupAttachment(BodyMesh);
	RevivalTrigger->SetSphereRadius(140.0f);
	RevivalTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RevivalTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	RevivalTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void AScrubbyDownedBodyBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AScrubbyDownedBodyBase, OwningPawn);
	DOREPLIFETIME(AScrubbyDownedBodyBase, OwningPlayerState);
	DOREPLIFETIME(AScrubbyDownedBodyBase, RevivalProgress);
	DOREPLIFETIME(AScrubbyDownedBodyBase, bIsBeingRevived);
}

void AScrubbyDownedBodyBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevivalTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AScrubbyDownedBodyBase::ServerInitializeForPlayer(APawn* InOwningPawn)
{
	if (!HasAuthority() || !IsValid(InOwningPawn))
	{
		return;
	}

	OwningPawn = InOwningPawn;
	OwningPlayerState = InOwningPawn->GetPlayerState();
}

bool AScrubbyDownedBodyBase::CanBeGrabbedBy_Implementation(APawn* GrabberPawn, EScrubbyHandSide /*Hand*/, EScrubbyHoldMode& OutPreferredHoldMode) const
{
	OutPreferredHoldMode = EScrubbyHoldMode::PhysicsDrag;
	return IsValid(GrabberPawn) && GrabberPawn != OwningPawn;
}

bool AScrubbyDownedBodyBase::ServerStartRevival(APawn* ReviverPawn)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !IsValid(ReviverPawn) || ReviverPawn == OwningPawn)
	{
		return false;
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = ReviverPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			return false;
		}
	}

	if (bRequireRitualItem && !DoesReviverHoldRitualItem(ReviverPawn))
	{
		return false;
	}

	if (FVector::DistSquared(GetActorLocation(), ReviverPawn->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		return false;
	}

	ActiveReviverPawn = ReviverPawn;
	bIsBeingRevived = true;
	OnRep_RevivalState();

	if (!World->GetTimerManager().IsTimerActive(RevivalTimerHandle))
	{
		World->GetTimerManager().SetTimer(
			RevivalTimerHandle,
			this,
			&AScrubbyDownedBodyBase::TickRevivalServer,
			0.05f,
			true);
	}

	return true;
}

void AScrubbyDownedBodyBase::ServerStopRevival(APawn* ReviverPawn)
{
	if (!HasAuthority())
	{
		return;
	}

	if (ReviverPawn == nullptr || ActiveReviverPawn.Get() == ReviverPawn)
	{
		ActiveReviverPawn.Reset();
		bIsBeingRevived = false;
		OnRep_RevivalState();

		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RevivalTimerHandle);
		}
	}
}

void AScrubbyDownedBodyBase::ServerInterruptRevival(AActor* Interrupter)
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bWasChanneling = bIsBeingRevived || RevivalProgress > 0.0f;
	ActiveReviverPawn.Reset();
	bIsBeingRevived = false;
	RevivalProgress = 0.0f;
	OnRep_RevivalState();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevivalTimerHandle);
	}

	if (bWasChanneling)
	{
		Multicast_OnRevivalInterrupted(Interrupter);
	}
}

void AScrubbyDownedBodyBase::TickRevivalServer()
{
	if (!HasAuthority() || !bIsBeingRevived)
	{
		return;
	}

	APawn* Reviver = ActiveReviverPawn.Get();
	if (!IsValid(Reviver) || !IsValid(OwningPawn))
	{
		ServerStopRevival(nullptr);
		return;
	}

	if (const AScrubbyPlayerBase* ReviverBase = Cast<AScrubbyPlayerBase>(Reviver))
	{
		if (ReviverBase->IsRagdolled())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (const UScrubbyDurabilityComponent* ReviverDurability = Reviver->FindComponentByClass<UScrubbyDurabilityComponent>())
	{
		if (ReviverDurability->IsSoulDetached())
		{
			ServerInterruptRevival(Reviver);
			return;
		}
	}

	if (FVector::DistSquared(GetActorLocation(), Reviver->GetActorLocation()) > FMath::Square(MaxReviveDistanceCm))
	{
		ServerStopRevival(Reviver);
		return;
	}

	if (AActor* GhostInterrupter = FindInterruptingGhostInRange())
	{
		ServerInterruptRevival(GhostInterrupter);
		return;
	}

	RevivalProgress = FMath::Clamp(RevivalProgress + (0.05f / FMath::Max(RevivalDurationSeconds, 0.5f)), 0.0f, 1.0f);
	OnRep_RevivalState();

	if (RevivalProgress >= 1.0f - KINDA_SMALL_NUMBER)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RevivalTimerHandle);
		}

		OwningPawn->SetActorLocation(GetActorLocation() + FVector(0.0f, 0.0f, 90.0f), false, nullptr, ETeleportType::TeleportPhysics);

		if (UScrubbyDurabilityComponent* TargetDurability = OwningPawn->FindComponentByClass<UScrubbyDurabilityComponent>())
		{
			TargetDurability->ServerRevivePlayer(1);
		}

		if (AScrubbyMissionPlayerState* ReviverPS = Reviver->GetPlayerState<AScrubbyMissionPlayerState>())
		{
			ReviverPS->ServerRecordRevive();
		}

		OnRevivalCompleted.Broadcast(OwningPawn, Reviver);
		Destroy();
	}
}

bool AScrubbyDownedBodyBase::DoesReviverHoldRitualItem(const APawn* ReviverPawn) const
{
	const UScrubbyGrabSyncComponent* GrabComp = ReviverPawn ? ReviverPawn->FindComponentByClass<UScrubbyGrabSyncComponent>() : nullptr;
	if (!GrabComp)
	{
		return false;
	}

	auto IsRitualActor = [](const FScrubbyHandSyncState& Hand) -> bool
	{
		return Hand.IsHolding() && Cast<AScrubbyRitualItemBase>(Hand.HeldActor) != nullptr;
	};

	return IsRitualActor(GrabComp->GetHandState(EScrubbyHandSide::Left))
		|| IsRitualActor(GrabComp->GetHandState(EScrubbyHandSide::Right));
}

AActor* AScrubbyDownedBodyBase::FindInterruptingGhostInRange() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const float RadiusSq = FMath::Square(GhostInterruptRadius);
	for (TActorIterator<AScrubbyGhostCharacter> It(World); It; ++It)
	{
		AScrubbyGhostCharacter* Ghost = *It;
		if (!IsValid(Ghost) || !Ghost->CanInterruptRevivalRitual())
		{
			continue;
		}

		if (FVector::DistSquared(GetActorLocation(), Ghost->GetActorLocation()) <= RadiusSq)
		{
			return Ghost;
		}
	}

	return nullptr;
}

void AScrubbyDownedBodyBase::OnRep_RevivalState()
{
	OnRevivalProgressChanged.Broadcast(RevivalProgress, bIsBeingRevived);
}

void AScrubbyDownedBodyBase::Multicast_OnRevivalInterrupted_Implementation(AActor* Interrupter)
{
	OnRevivalInterrupted.Broadcast(Interrupter);
}
