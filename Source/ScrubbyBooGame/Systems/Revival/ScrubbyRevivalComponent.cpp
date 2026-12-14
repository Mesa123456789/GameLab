// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyRevivalComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInterface.h"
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

	if (bIsInSpiritForm || IsOwnerLocallyControlled())
	{
		RefreshAllSpiritVisualsForLocalViewer(GetWorld());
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
	RefreshAllSpiritVisualsForLocalViewer(GetWorld());
	OnSpiritFormChanged.Broadcast(bIsInSpiritForm);
}

void UScrubbyRevivalComponent::RefreshAllSpiritVisualsForLocalViewer(UWorld* World)
{
	if (!World)
	{
		return;
	}

	bool bLocalViewerIsSpirit = false;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController())
		{
			if (const APawn* LocalPawn = PC->GetPawn())
			{
				if (const UScrubbyRevivalComponent* LocalRevival = LocalPawn->FindComponentByClass<UScrubbyRevivalComponent>())
				{
					bLocalViewerIsSpirit = LocalRevival->IsInSpiritForm();
				}
			}
			break;
		}
	}

	if (const AGameStateBase* GS = World->GetGameState())
	{
		for (const APlayerState* PS : GS->PlayerArray)
		{
			if (const APawn* PlayerPawn = PS ? PS->GetPawn() : nullptr)
			{
				if (UScrubbyRevivalComponent* RevivalComp = PlayerPawn->FindComponentByClass<UScrubbyRevivalComponent>())
				{
					RevivalComp->ApplySpiritFormPawnVisuals(RevivalComp->IsInSpiritForm(), bLocalViewerIsSpirit);
				}
			}
		}
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr)
		{
			if (UScrubbyRevivalComponent* RevivalComp = PlayerPawn->FindComponentByClass<UScrubbyRevivalComponent>())
			{
				RevivalComp->ApplySpiritFormPawnVisuals(RevivalComp->IsInSpiritForm(), bLocalViewerIsSpirit);
			}
		}
	}
}

void UScrubbyRevivalComponent::ApplySpiritFormPawnVisuals(bool bInSpirit, bool bLocalViewerIsSpirit)
{
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = OwnerChar->GetMesh();
	UCapsuleComponent* CapsuleComp = OwnerChar->GetCapsuleComponent();

	if (bInSpirit)
	{
		if (!bHasSavedSpiritCollision)
		{
			if (MeshComp)
			{
				SavedMeshCollisionEnabled = MeshComp->GetCollisionEnabled();
				SavedOverlayMaterial = MeshComp->GetOverlayMaterial();
			}
			if (CapsuleComp)
			{
				SavedCapsulePawnResponse = CapsuleComp->GetCollisionResponseToChannel(ECC_Pawn);
				SavedCapsulePhysicsBodyResponse = CapsuleComp->GetCollisionResponseToChannel(ECC_PhysicsBody);
				SavedCapsuleVisibilityResponse = CapsuleComp->GetCollisionResponseToChannel(ECC_Visibility);
			}
			bHasSavedSpiritCollision = true;
		}

		if (MeshComp)
		{
			const bool bShowAsGhostToLocalSpirit = bLocalViewerIsSpirit && !IsOwnerLocallyControlled();
			if (bShowAsGhostToLocalSpirit)
			{
				MeshComp->SetHiddenInGame(false, true);
				MeshComp->SetVisibility(true, true);
				MeshComp->SetOverlayMaterial(SpiritOverlayMaterial);
			}
			else
			{
				MeshComp->SetHiddenInGame(true, true);
				MeshComp->SetVisibility(false, true);
				MeshComp->SetOverlayMaterial(nullptr);
			}
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		if (CapsuleComp)
		{
			CapsuleComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			CapsuleComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
			CapsuleComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		}
	}
	else
	{
		if (MeshComp)
		{
			MeshComp->SetHiddenInGame(false, true);
			MeshComp->SetVisibility(true, true);
			MeshComp->SetOverlayMaterial(bHasSavedSpiritCollision ? SavedOverlayMaterial.Get() : nullptr);
			MeshComp->SetCollisionEnabled(bHasSavedSpiritCollision ? SavedMeshCollisionEnabled : ECollisionEnabled::QueryAndPhysics);
		}

		if (CapsuleComp && bHasSavedSpiritCollision)
		{
			CapsuleComp->SetCollisionResponseToChannel(ECC_Pawn, SavedCapsulePawnResponse);
			CapsuleComp->SetCollisionResponseToChannel(ECC_PhysicsBody, SavedCapsulePhysicsBodyResponse);
			CapsuleComp->SetCollisionResponseToChannel(ECC_Visibility, SavedCapsuleVisibilityResponse);
		}
	}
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
