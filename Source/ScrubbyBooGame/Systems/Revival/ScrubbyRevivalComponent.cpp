// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/Revival/ScrubbyRevivalComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/AI/ScrubbyNoblemanBehaviorComponent.h"
#include "Systems/Grab/ScrubbyGrabSyncComponent.h"
#include "Systems/Player/ScrubbyDurabilityComponent.h"
#include "Systems/Player/ScrubbyPlayerBase.h"
#include "Systems/Revival/ScrubbyDownedBodyBase.h"
#include "Systems/Revival/ScrubbyRitualItemBase.h"
#include "Systems/Settings/ScrubbySettingsSubsystem.h"
#include "Systems/VoiceCasting/Data/VoiceSpellDefinitionDataAsset.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"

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

			if (UVoiceCastingComponent* VoiceCast = OwnerActor->FindComponentByClass<UVoiceCastingComponent>())
			{
				VoiceCast->OnServerChantResolved.AddUObject(this, &UScrubbyRevivalComponent::HandleServerVoiceChantResolved);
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

AScrubbyRitualItemBase* UScrubbyRevivalComponent::GetHeldRitualItemForPawn(const APawn* TargetPawn) const
{
	const UScrubbyGrabSyncComponent* GrabSync = IsValid(TargetPawn) ? TargetPawn->FindComponentByClass<UScrubbyGrabSyncComponent>() : nullptr;
	if (!GrabSync)
	{
		return nullptr;
	}

	if (AScrubbyRitualItemBase* LeftTalisman = Cast<AScrubbyRitualItemBase>(GrabSync->GetHeldActor(EScrubbyHandSide::Left)))
	{
		return LeftTalisman;
	}
	if (AScrubbyRitualItemBase* RightTalisman = Cast<AScrubbyRitualItemBase>(GrabSync->GetHeldActor(EScrubbyHandSide::Right)))
	{
		return RightTalisman;
	}
	return nullptr;
}

AScrubbyRitualItemBase* UScrubbyRevivalComponent::GetHeldRitualItem() const
{
	return GetHeldRitualItemForPawn(Cast<APawn>(GetOwner()));
}

AScrubbyDownedBodyBase* UScrubbyRevivalComponent::FindBestRevivableDownedBody() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!IsValid(OwnerPawn) || !World)
	{
		return nullptr;
	}

	const FVector ViewLoc = OwnerPawn->GetPawnViewLocation();
	const FVector ViewDir = OwnerPawn->GetBaseAimRotation().Vector();
	const FVector OwnerLoc = OwnerPawn->GetActorLocation();

	AScrubbyDownedBodyBase* BestBody = nullptr;
	float BestScore = -FLT_MAX;

	for (TActorIterator<AScrubbyDownedBodyBase> It(World); It; ++It)
	{
		AScrubbyDownedBodyBase* Candidate = *It;
		if (!IsValid(Candidate) || Candidate->IsActorBeingDestroyed() || Candidate->GetOwningSoulPawn() == OwnerPawn || Candidate->IsCarried())
		{
			continue;
		}

		const FVector BodyLoc = Candidate->GetBodyWorldLocation();
		const float MaxDist = Candidate->GetMaxReviveDistanceCm();
		const float DistSq = FVector::DistSquared(BodyLoc, OwnerLoc);
		if (DistSq > FMath::Square(MaxDist))
		{
			continue;
		}

		const float Dist = FMath::Sqrt(DistSq);
		const FVector ToBodyDir = (BodyLoc - ViewLoc).GetSafeNormal();
		const float AimDot = FVector::DotProduct(ViewDir, ToBodyDir);
		const float Score = (AimDot * 2.0f) - (Dist / FMath::Max(MaxDist, 1.0f));
		if (Score > BestScore)
		{
			BestScore = Score;
			BestBody = Candidate;
		}
	}

	return BestBody;
}

bool UScrubbyRevivalComponent::TryBeginVoiceRevivalFromUseTool()
{
	if (!IsOwnerLocallyControlled() || bIsInSpiritForm)
	{
		return false;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!IsValid(OwnerPawn))
	{
		return false;
	}

	if (const AScrubbyPlayerBase* PlayerBase = Cast<AScrubbyPlayerBase>(OwnerPawn))
	{
		if (PlayerBase->IsRagdolled())
		{
			return false;
		}
	}

	AScrubbyRitualItemBase* Talisman = GetHeldRitualItem();
	UVoiceSpellDefinitionDataAsset* RevivalSpell = Talisman ? Talisman->GetRevivalSpellDefinition() : nullptr;
	if (!RevivalSpell || RevivalSpell->SpellId.IsNone())
	{
		return false;
	}

	AScrubbyDownedBodyBase* TargetBody = FindBestRevivableDownedBody();
	if (!TargetBody || TargetBody->IsBeingRevived() || TargetBody->HasInterruptingGhostInRange())
	{
		return false;
	}

	UVoiceCastingComponent* VoiceCast = OwnerPawn->FindComponentByClass<UVoiceCastingComponent>();
	if (!VoiceCast || VoiceCast->IsActivelyChanting())
	{
		return false;
	}

	VoiceCast->RegisterAuxiliarySpellDefinition(RevivalSpell);

	if (HasOwnerAuthority())
	{
		Server_BeginVoiceRevival_Implementation(TargetBody, Talisman);
	}
	else
	{
		Server_BeginVoiceRevival(TargetBody, Talisman);
	}

	EVoiceCastInputMode CastMode = EVoiceCastInputMode::Voice;
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UScrubbySettingsSubsystem* Settings = GI->GetSubsystem<UScrubbySettingsSubsystem>())
			{
				CastMode = Settings->GetSkillCastMode();
			}
		}
	}

	bool bStarted = false;
	switch (CastMode)
	{
	case EVoiceCastInputMode::Voice:
		bStarted = VoiceCast->BeginChant(RevivalSpell->SpellId);
		break;

	case EVoiceCastInputMode::NoMicHold:
		bStarted = VoiceCast->BeginNoMicHoldCast(RevivalSpell->SpellId);
		break;

	case EVoiceCastInputMode::NoMicTyped:
		bStarted = VoiceCast->BeginNoMicTypedChant(RevivalSpell->SpellId);
		break;
	}

	bLocalVoiceRevivalActive = bStarted;
	return bStarted;
}

void UScrubbyRevivalComponent::EndVoiceRevivalFromUseTool()
{
	if (!IsOwnerLocallyControlled() || !bLocalVoiceRevivalActive)
	{
		return;
	}

	bLocalVoiceRevivalActive = false;

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UVoiceCastingComponent* VoiceCast = OwnerPawn ? OwnerPawn->FindComponentByClass<UVoiceCastingComponent>() : nullptr;
	if (!VoiceCast)
	{
		return;
	}

	EVoiceCastInputMode CastMode = EVoiceCastInputMode::Voice;
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UScrubbySettingsSubsystem* Settings = GI->GetSubsystem<UScrubbySettingsSubsystem>())
			{
				CastMode = Settings->GetSkillCastMode();
			}
		}
	}

	switch (CastMode)
	{
	case EVoiceCastInputMode::Voice:
		VoiceCast->EndChant(true);
		break;

	case EVoiceCastInputMode::NoMicHold:
		VoiceCast->EndNoMicHoldCast();
		break;

	case EVoiceCastInputMode::NoMicTyped:
		break;
	}
}

void UScrubbyRevivalComponent::Server_BeginVoiceRevival_Implementation(AScrubbyDownedBodyBase* DownedBody, AScrubbyRitualItemBase* RitualItem)
{
	if (!HasOwnerAuthority() || bIsInSpiritForm || !IsValid(DownedBody) || !IsValid(RitualItem))
	{
		return;
	}

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!IsValid(OwnerPawn))
	{
		return;
	}

	const UScrubbyGrabSyncComponent* GrabSync = OwnerPawn->FindComponentByClass<UScrubbyGrabSyncComponent>();
	const bool bHoldsPassedTalisman = GrabSync
		&& (GrabSync->GetHeldActor(EScrubbyHandSide::Left) == RitualItem || GrabSync->GetHeldActor(EScrubbyHandSide::Right) == RitualItem);
	if (!bHoldsPassedTalisman)
	{
		return;
	}

	UVoiceSpellDefinitionDataAsset* RevivalSpell = RitualItem->GetRevivalSpellDefinition();
	UVoiceCastingComponent* VoiceCast = OwnerPawn->FindComponentByClass<UVoiceCastingComponent>();
	if (!RevivalSpell || RevivalSpell->SpellId.IsNone() || !VoiceCast)
	{
		return;
	}

	VoiceCast->RegisterAuxiliarySpellDefinition(RevivalSpell);

	if (DownedBody->ServerBeginVoiceRevival(OwnerPawn))
	{
		ActiveVoiceReviveTarget = DownedBody;
		ActiveVoiceReviveTalisman = RitualItem;
		ActiveVoiceReviveSpellId = RevivalSpell->SpellId;
		ActiveReviveTarget = DownedBody;
	}
	else if (VoiceCast->IsActivelyChanting())
	{
		VoiceCast->ServerInterruptActiveChant();
	}
}

void UScrubbyRevivalComponent::HandleServerVoiceChantResolved(FName SpellId, bool bSucceeded)
{
	if (!HasOwnerAuthority() || ActiveVoiceReviveSpellId.IsNone() || SpellId != ActiveVoiceReviveSpellId)
	{
		return;
	}

	AScrubbyDownedBodyBase* Body = ActiveVoiceReviveTarget.Get();
	AScrubbyRitualItemBase* Talisman = ActiveVoiceReviveTalisman.Get();
	APawn* OwnerPawn = Cast<APawn>(GetOwner());

	ActiveVoiceReviveTarget.Reset();
	ActiveVoiceReviveTalisman.Reset();
	ActiveVoiceReviveSpellId = NAME_None;
	ActiveReviveTarget.Reset();

	if (!IsValid(Body))
	{
		return;
	}

	if (bSucceeded)
	{
		APawn* RevivedPawn = Body->GetOwningSoulPawn();
		if (Body->ServerCompleteVoiceRevival(OwnerPawn))
		{
			if (IsValid(Talisman))
			{
				Talisman->ServerNotifyRevivalCompleted(OwnerPawn, RevivedPawn);
			}
		}
		else
		{
			Body->ServerStopRevival(OwnerPawn);
		}
	}
	else
	{
		Body->ServerStopRevival(OwnerPawn);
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
