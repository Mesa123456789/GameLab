// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyRevivalComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyNoblemanBehaviorComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyDownedBodyBase.h"

UScrubbyRevivalComponent::UScrubbyRevivalComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = false;
}

void UScrubbyRevivalComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyRevivalComponent, bIsInSpiritForm);
	DOREPLIFETIME(UScrubbyRevivalComponent, bSpiritKnockAvailable);
	DOREPLIFETIME(UScrubbyRevivalComponent, SpawnedDownedBody);
}

void UScrubbyRevivalComponent::BeginPlay()
{
	Super::BeginPlay();

	if (HasOwnerAuthority())
	{
		if (AActor* OwnerActor = GetOwner())
		{
			if (UScrubbyDurabilityComponent* DurabilityComp = OwnerActor->FindComponentByClass<UScrubbyDurabilityComponent>())
			{
				DurabilityComp->OnSoulDetachedChanged.AddUniqueDynamic(this, &UScrubbyRevivalComponent::HandleSoulDetachedChanged);
			}

			if (AScrubbyPlayerBase* PlayerBase = Cast<AScrubbyPlayerBase>(OwnerActor))
			{
				PlayerBase->OnRagdollStateChanged.AddUniqueDynamic(this, &UScrubbyRevivalComponent::HandleOwnerRagdollChanged);
			}
		}
	}
}

void UScrubbyRevivalComponent::TriggerSpiritKnock(FVector TargetLocation)
{
	if (!IsOwnerLocallyControlled() || !bIsInSpiritForm || !bSpiritKnockAvailable)
	{
		return;
	}

	if (HasOwnerAuthority())
	{
		Server_TriggerSpiritKnock_Implementation(FVector_NetQuantize10(TargetLocation));
	}
	else
	{
		Server_TriggerSpiritKnock(FVector_NetQuantize10(TargetLocation));
	}
}

void UScrubbyRevivalComponent::BeginReviveBody(AScrubbyDownedBodyBase* DownedBody)
{
	if (!IsOwnerLocallyControlled() || !IsValid(DownedBody) || bIsInSpiritForm)
	{
		return;
	}

	if (HasOwnerAuthority())
	{
		Server_BeginReviveBody_Implementation(DownedBody);
	}
	else
	{
		Server_BeginReviveBody(DownedBody);
	}
}

void UScrubbyRevivalComponent::EndReviveBody()
{
	if (!IsOwnerLocallyControlled())
	{
		return;
	}

	if (HasOwnerAuthority())
	{
		Server_EndReviveBody_Implementation();
	}
	else
	{
		Server_EndReviveBody();
	}
}

void UScrubbyRevivalComponent::ServerInterruptActiveRevival()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (AScrubbyDownedBodyBase* Body = ActiveReviveTarget.Get())
	{
		Body->ServerInterruptRevival(GetOwner());
	}
	ActiveReviveTarget.Reset();
}

void UScrubbyRevivalComponent::Server_TriggerSpiritKnock_Implementation(FVector_NetQuantize10 TargetLocation)
{
	const AActor* OwnerActor = GetOwner();
	if (!HasOwnerAuthority() || !OwnerActor || !bIsInSpiritForm || !bSpiritKnockAvailable)
	{
		return;
	}

	const FVector KnockLoc = (FVector::DistSquared(OwnerActor->GetActorLocation(), FVector(TargetLocation)) <= FMath::Square(SpiritKnockMaxDistanceCm))
		? FVector(TargetLocation)
		: OwnerActor->GetActorLocation();

	bSpiritKnockAvailable = false;

	AScrubbyGhostCharacter::ReportGhostNoise(this, KnockLoc, SpiritKnockNoiseLoudness, GetOwner(), 0.0f);
	UScrubbyNoblemanBehaviorComponent::ReportNoblemanNoise(this, KnockLoc, GetOwner());
	Multicast_OnSpiritKnock(FVector_NetQuantize10(KnockLoc));
}

void UScrubbyRevivalComponent::Server_BeginReviveBody_Implementation(AScrubbyDownedBodyBase* DownedBody)
{
	if (!HasOwnerAuthority() || !IsValid(DownedBody) || bIsInSpiritForm)
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn && DownedBody->ServerStartRevival(OwnerPawn))
	{
		ActiveReviveTarget = DownedBody;
	}
}

void UScrubbyRevivalComponent::Server_EndReviveBody_Implementation()
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	if (AScrubbyDownedBodyBase* Body = ActiveReviveTarget.Get())
	{
		Body->ServerStopRevival(Cast<APawn>(GetOwner()));
	}
	ActiveReviveTarget.Reset();
}

void UScrubbyRevivalComponent::HandleSoulDetachedChanged(bool bNewSoulDetached)
{
	if (!HasOwnerAuthority())
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();

	if (bNewSoulDetached)
	{
		ServerInterruptActiveRevival();

		bIsInSpiritForm = true;
		bSpiritKnockAvailable = true;

		if (World && OwnerPawn && !IsValid(SpawnedDownedBody) && DownedBodyClass)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FTransform SpawnTM(OwnerPawn->GetActorRotation(), OwnerPawn->GetActorLocation());
			if (AScrubbyDownedBodyBase* Body = World->SpawnActor<AScrubbyDownedBodyBase>(DownedBodyClass, SpawnTM, SpawnParams))
			{
				Body->ServerInitializeForPlayer(OwnerPawn);
				SpawnedDownedBody = Body;
			}
		}

		OnRep_IsInSpiritForm();
	}
	else
	{
		bIsInSpiritForm = false;
		bSpiritKnockAvailable = false;
		if (IsValid(SpawnedDownedBody))
		{
			SpawnedDownedBody->Destroy();
		}
		SpawnedDownedBody = nullptr;
		OnRep_IsInSpiritForm();
	}
}

void UScrubbyRevivalComponent::HandleOwnerRagdollChanged(bool bNewRagdolled)
{
	if (bNewRagdolled && HasOwnerAuthority())
	{
		ServerInterruptActiveRevival();
	}
}

void UScrubbyRevivalComponent::OnRep_IsInSpiritForm()
{
	OnSpiritFormChanged.Broadcast(bIsInSpiritForm);
}

void UScrubbyRevivalComponent::Multicast_OnSpiritKnock_Implementation(FVector_NetQuantize10 KnockLocation)
{
	OnSpiritKnockTriggered.Broadcast(FVector(KnockLocation));
}

bool UScrubbyRevivalComponent::HasOwnerAuthority() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor && OwnerActor->HasAuthority();
}

bool UScrubbyRevivalComponent::IsOwnerLocallyControlled() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	return OwnerPawn && OwnerPawn->IsLocallyControlled();
}
