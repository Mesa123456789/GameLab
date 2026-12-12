// Copyright Epic Games, Inc. All Rights Reserved.

#include "Systems/VoiceChat/ScrubbyVoiceChatComponent.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Interfaces/VoiceInterface.h"
#include "Net/UnrealNetwork.h"
#include "Net/VoiceConfig.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "ScrubbyBooGame.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundEffectSource.h"
#include "Systems/AI/ScrubbyGhostCharacter.h"
#include "Systems/VoiceCasting/Gameplay/VoiceCastingComponent.h"
#include "Systems/VoiceChat/ScrubbyVOIPTalker.h"
#include "Systems/VoiceChat/ScrubbyVoiceChatSubsystem.h"

DECLARE_CYCLE_STAT(TEXT("VoiceChat Tick"), STAT_ScrubbyVoiceChatTick, STATGROUP_ScrubbyBoo);

UScrubbyVoiceChatComponent::UScrubbyVoiceChatComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
}

void UScrubbyVoiceChatComponent::BeginPlay()
{
	Super::BeginPlay();

	CreateVoiceAttachAnchor();

	if (UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem())
	{
		Subsystem->OnVoiceSettingsChanged.AddUniqueDynamic(this, &UScrubbyVoiceChatComponent::HandleSubsystemSettingsChanged);
		Subsystem->OnPlayerMuteOrVolumeChanged.AddUniqueDynamic(this, &UScrubbyVoiceChatComponent::HandleSubsystemPlayerPrefChanged);

		if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
		{
			if (OwnerPawn->IsLocallyControlled())
			{
				const bool bDesiredSelfMute = Subsystem->IsSelfMuted();
				if (GetOwner()->HasAuthority())
				{
					bIsSelfMuted = bDesiredSelfMute;
					OnRep_IsSelfMuted();
				}
				else
				{
					bIsSelfMuted = bDesiredSelfMute;
					Server_SetSelfMuted(bDesiredSelfMute);
				}
			}
		}
	}

	TrySetupTalkerAndChannel();
	RefreshLocalVoiceTransmission(true);
}

void UScrubbyVoiceChatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem())
	{
		Subsystem->OnVoiceSettingsChanged.RemoveDynamic(this, &UScrubbyVoiceChatComponent::HandleSubsystemSettingsChanged);
		Subsystem->OnPlayerMuteOrVolumeChanged.RemoveDynamic(this, &UScrubbyVoiceChatComponent::HandleSubsystemPlayerPrefChanged);
	}

	if (APlayerController* LocalPC = GetLocalOwningController())
	{
		if (bLastTransmittingState)
		{
			LocalPC->ToggleSpeaking(false);
			bLastTransmittingState = false;
		}
	}

	if (VOIPTalker)
	{
		VOIPTalker->OnTalkingStateChangedNative = nullptr;
		VOIPTalker->DestroyComponent();
		VOIPTalker = nullptr;
	}

	if (VoiceAttachAnchor)
	{
		VoiceAttachAnchor->DestroyComponent();
		VoiceAttachAnchor = nullptr;
	}

	RegisteredPlayerState.Reset();
	Super::EndPlay(EndPlayReason);
}

void UScrubbyVoiceChatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UScrubbyVoiceChatComponent, VoiceChannel);
	DOREPLIFETIME(UScrubbyVoiceChatComponent, bIsSelfMuted);
}

void UScrubbyVoiceChatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UScrubbyVoiceChatComponent_TickComponent);
	SCOPE_CYCLE_COUNTER(STAT_ScrubbyVoiceChatTick);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	TrySetupTalkerAndChannel();

	if (!bHasAppliedInitialTransmission)
	{
		RefreshLocalVoiceTransmission(false);
	}

	UpdateAmplitudeAndSpeaking(DeltaTime);
	UpdateLocalGhostNoiseReporting();
}

void UScrubbyVoiceChatComponent::SetPushToTalkActive(bool bPressed)
{
	if (bPushToTalkHeld == bPressed)
	{
		return;
	}

	bPushToTalkHeld = bPressed;
	RefreshLocalVoiceTransmission(false);
}

void UScrubbyVoiceChatComponent::ServerSetVoiceChannel(EScrubbyVoiceChannel NewChannel)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || VoiceChannel == NewChannel)
	{
		return;
	}

	VoiceChannel = NewChannel;
	OnRep_VoiceChannel();
	RefreshAllServerChannelMuteRules(GetWorld());
}

void UScrubbyVoiceChatComponent::ServerSetPlayerDead(bool bIsDead)
{
	ServerSetVoiceChannel(bIsDead ? EScrubbyVoiceChannel::DeadSpectator : EScrubbyVoiceChannel::ProximityAlive);
}

void UScrubbyVoiceChatComponent::OnRep_VoiceChannel()
{
	ApplyRemoteTalkerAudioSettingsAndVolume();
	OnVoiceChannelChanged.Broadcast(VoiceChannel);
	BP_OnVoiceChannelChanged(VoiceChannel);
}

void UScrubbyVoiceChatComponent::OnRep_IsSelfMuted()
{
	OnSelfMuteChanged.Broadcast(bIsSelfMuted);

	if (bIsSelfMuted && bIsSpeaking)
	{
		bIsSpeaking = false;
		SmoothedAmplitude = 0.0f;
		OnSpeakingStateChanged.Broadcast(false);
		BP_OnSpeakingStateChanged(false);
	}
}

void UScrubbyVoiceChatComponent::Server_SetSelfMuted_Implementation(bool bNewMuted)
{
	if (bIsSelfMuted == bNewMuted)
	{
		return;
	}

	bIsSelfMuted = bNewMuted;
	OnRep_IsSelfMuted();
}

bool UScrubbyVoiceChatComponent::Server_ReportVoiceLoudness_Validate(float NormalizedAmplitude)
{
	return FMath::IsFinite(NormalizedAmplitude) && NormalizedAmplitude >= 0.0f && NormalizedAmplitude <= 1.5f;
}

void UScrubbyVoiceChatComponent::Server_ReportVoiceLoudness_Implementation(float NormalizedAmplitude)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || !bEnableGhostHearing)
	{
		return;
	}

	if (VoiceChannel != EScrubbyVoiceChannel::ProximityAlive || bIsSelfMuted)
	{
		return;
	}

	if (bSuppressGhostNoiseDuringVoiceCasting && IsVoiceCastingActivelyChanting())
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if ((Now - LastServerGhostNoiseTime) < static_cast<double>(GhostNoiseReportInterval * 0.85f))
	{
		return;
	}

	const float Amp = FMath::Clamp(NormalizedAmplitude, 0.0f, 1.0f);
	if (Amp < GhostWhisperSafeThreshold)
	{
		return;
	}

	LastServerGhostNoiseTime = Now;

	float Loudness = 0.0f;
	bool bTriggeredSprint = false;
	if (Amp >= GhostSprintAmplitudeThreshold)
	{
		const float Alpha = FMath::Clamp(FMath::GetRangePct(GhostSprintAmplitudeThreshold, 1.0f, Amp), 0.0f, 1.0f);
		Loudness = FMath::Lerp(GhostSprintMinLoudness, GhostSprintMaxLoudness, Alpha);
		bTriggeredSprint = true;
	}
	else
	{
		const float Alpha = FMath::Clamp(FMath::GetRangePct(GhostWhisperSafeThreshold, GhostSprintAmplitudeThreshold, Amp), 0.0f, 1.0f);
		Loudness = FMath::Lerp(GhostInvestigateMinLoudness, GhostInvestigateMaxLoudness, Alpha);
	}

	AScrubbyGhostCharacter::ReportGhostNoise(Owner, Owner->GetActorLocation(), Loudness, Owner, GhostNoiseMaxRange);
	BP_OnGhostHeardVoice(Loudness, bTriggeredSprint);
}

void UScrubbyVoiceChatComponent::HandleSubsystemSettingsChanged(const FScrubbyVoiceChatUserSettings& NewSettings)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn && OwnerPawn->IsLocallyControlled())
	{
		if (GetOwner()->HasAuthority())
		{
			if (bIsSelfMuted != NewSettings.bIsSelfMuted)
			{
				bIsSelfMuted = NewSettings.bIsSelfMuted;
				OnRep_IsSelfMuted();
			}
		}
		else if (bIsSelfMuted != NewSettings.bIsSelfMuted)
		{
			bIsSelfMuted = NewSettings.bIsSelfMuted;
			Server_SetSelfMuted(NewSettings.bIsSelfMuted);
		}

		RefreshLocalVoiceTransmission(true);
	}
	else
	{
		ApplyRemoteTalkerAudioSettingsAndVolume();
	}
}

void UScrubbyVoiceChatComponent::HandleSubsystemPlayerPrefChanged(const FString& TargetNetIdString, bool bMuted, float Volume)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	if (const APlayerState* PS = OwnerPawn->GetPlayerState())
	{
		if (UScrubbyVoiceChatSubsystem::GetPlayerNetIdString(PS) == TargetNetIdString)
		{
			ApplyRemoteTalkerAudioSettingsAndVolume();
		}
	}
}

void UScrubbyVoiceChatComponent::CreateVoiceAttachAnchor()
{
	AActor* Owner = GetOwner();
	if (!Owner || VoiceAttachAnchor)
	{
		return;
	}

	USceneComponent* ParentComp = Owner->GetRootComponent();
	FName SocketToUse = NAME_None;

	if (const ACharacter* OwnerChar = Cast<ACharacter>(Owner))
	{
		if (USkeletalMeshComponent* MeshComp = OwnerChar->GetMesh())
		{
			ParentComp = MeshComp;
			if (!VoiceAttachSocketName.IsNone() && MeshComp->DoesSocketExist(VoiceAttachSocketName))
			{
				SocketToUse = VoiceAttachSocketName;
			}
		}
	}

	if (!ParentComp)
	{
		return;
	}

	VoiceAttachAnchor = NewObject<USceneComponent>(Owner, TEXT("ScrubbyVoiceAttachAnchor"));
	if (VoiceAttachAnchor)
	{
		VoiceAttachAnchor->AttachToComponent(ParentComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketToUse);
		VoiceAttachAnchor->RegisterComponent();
	}
}

void UScrubbyVoiceChatComponent::TrySetupTalkerAndChannel()
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn)
	{
		return;
	}

	APlayerState* PS = OwnerPawn->GetPlayerState();
	if (!IsValid(PS) || !PS->GetUniqueId().IsValid())
	{
		return;
	}

	if (OwnerPawn->HasAuthority() && !bServerChannelInitDone)
	{
		bServerChannelInitDone = true;
		RefreshAllServerChannelMuteRules(GetWorld());
	}

	// Only remote (non-locally-controlled) pawns need a UVOIPTalker playback component.
	if (OwnerPawn->IsLocallyControlled())
	{
		return;
	}

	if (RegisteredPlayerState.Get() == PS && VOIPTalker)
	{
		return;
	}

	if (!VOIPTalker)
	{
		VOIPTalker = NewObject<UScrubbyVOIPTalker>(OwnerPawn, TEXT("ScrubbyVOIPTalker"));
		if (!VOIPTalker)
		{
			return;
		}
		VOIPTalker->RegisterComponent();
		VOIPTalker->OnTalkingStateChangedNative = [this](bool /*bNowTalking*/)
		{
			ApplyRemoteTalkerAudioSettingsAndVolume();
		};
	}

	VOIPTalker->RegisterWithPlayerState(PS);
	RegisteredPlayerState = PS;

	if (const UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem())
	{
		Subsystem->SyncEngineMuteForPlayer(PS);
	}

	ApplyRemoteTalkerAudioSettingsAndVolume();
}

void UScrubbyVoiceChatComponent::RefreshLocalVoiceTransmission(bool bForceApply)
{
	APlayerController* LocalPC = GetLocalOwningController();
	if (!LocalPC)
	{
		return;
	}

	const UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem();
	const EScrubbyVoiceInputMode Mode = Subsystem ? Subsystem->GetVoiceInputMode() : EScrubbyVoiceInputMode::OpenMic;
	const bool bEffectiveSelfMuted = Subsystem ? Subsystem->IsSelfMuted() : bIsSelfMuted;
	const bool bShouldTransmit = !bEffectiveSelfMuted && (Mode == EScrubbyVoiceInputMode::OpenMic || bPushToTalkHeld);

	if (bForceApply || !bHasAppliedInitialTransmission || bLastTransmittingState != bShouldTransmit)
	{
		LocalPC->ToggleSpeaking(bShouldTransmit);
		bLastTransmittingState = bShouldTransmit;
		bHasAppliedInitialTransmission = true;
	}
}

void UScrubbyVoiceChatComponent::ApplyRemoteTalkerAudioSettingsAndVolume()
{
	if (!VOIPTalker)
	{
		return;
	}

	const bool bSpatialize = (VoiceChannel == EScrubbyVoiceChannel::ProximityAlive);
	USoundAttenuation* EffectiveAttenuation = bSpatialize ? GetOrCreateFallbackAttenuation() : nullptr;

	USoundEffectSourcePresetChain* EffectiveChain = VoiceSourceEffectChain.Get();
	if (VoiceChannel == EScrubbyVoiceChannel::DeadSpectator && DeadSpectatorSourceEffectChain)
	{
		EffectiveChain = DeadSpectatorSourceEffectChain.Get();
	}

	VOIPTalker->ApplyLiveAudioSettings(bSpatialize, VoiceAttachAnchor, EffectiveAttenuation, EffectiveChain);

	float EffectiveVolume = 1.0f;
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (const UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem())
		{
			if (const APlayerState* PS = OwnerPawn->GetPlayerState())
			{
				EffectiveVolume = Subsystem->GetEffectiveVolumeForPlayer(PS);
			}
			else
			{
				EffectiveVolume = Subsystem->GetVoiceSettings().MasterVoiceVolume;
			}
		}
	}

	VOIPTalker->SetLiveVolumeMultiplier(EffectiveVolume);
}

USoundAttenuation* UScrubbyVoiceChatComponent::GetOrCreateFallbackAttenuation()
{
	if (ProximityAttenuationSettings)
	{
		return ProximityAttenuationSettings;
	}

	if (!FallbackAttenuationSettings)
	{
		FallbackAttenuationSettings = NewObject<USoundAttenuation>(this, TEXT("FallbackVoiceAttenuation"));
		if (FallbackAttenuationSettings)
		{
			FSoundAttenuationSettings& Att = FallbackAttenuationSettings->Attenuation;
			Att.bSpatialize = true;
			Att.SpatializationAlgorithm = SPATIALIZATION_Default;
			Att.bAttenuate = true;
			Att.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
			Att.AttenuationShape = EAttenuationShape::Sphere;
			Att.AttenuationShapeExtents = FVector(FallbackInnerRadiusCm);
			Att.FalloffDistance = FallbackFalloffDistanceCm;
			Att.bEnableOcclusion = bEnableWallOcclusion;
			Att.OcclusionTraceChannel = ECC_Visibility;
			Att.OcclusionLowPassFilterFrequency = FallbackOcclusionLPFFreq;
			Att.OcclusionVolumeAttenuation = FallbackOcclusionVolumeAttenuation;
			Att.OcclusionInterpolationTime = 0.15f;
		}
	}

	return FallbackAttenuationSettings;
}

void UScrubbyVoiceChatComponent::UpdateAmplitudeAndSpeaking(float DeltaTime)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn)
	{
		return;
	}

	float TargetAmplitude = 0.0f;
	bool bTalkerActive = false;
	const UScrubbyVoiceChatSubsystem* Subsystem = GetVoiceChatSubsystem();

	if (OwnerPawn->IsLocallyControlled())
	{
		const bool bTransmitting = bLastTransmittingState && !bIsSelfMuted;
		if (bTransmitting && Subsystem)
		{
			TargetAmplitude = Subsystem->GetLocalMicAmplitude();
		}
	}
	else if (!bIsSelfMuted)
	{
		const APlayerState* PS = OwnerPawn->GetPlayerState();
		const bool bLocallyMuted = Subsystem && PS && Subsystem->IsPlayerMuted(PS);
		if (!bLocallyMuted && VOIPTalker)
		{
			bTalkerActive = VOIPTalker->IsTalkingActive();
			float RawLevel = VOIPTalker->GetVoiceLevel();

			if (RawLevel <= KINDA_SMALL_NUMBER && bTalkerActive && PS && PS->GetUniqueId().IsValid())
			{
				if (const IOnlineSubsystem* OSS = Online::GetSubsystem(GetWorld()))
				{
					if (const IOnlineVoicePtr VoiceInt = OSS->GetVoiceInterface())
					{
						const float RemoteAmp = VoiceInt->GetAmplitudeOfRemoteTalker(*PS->GetUniqueId());
						if (RemoteAmp > 0.0f)
						{
							RawLevel = RemoteAmp;
						}
					}
				}
			}

			TargetAmplitude = FMath::Clamp(RawLevel * RemoteAmplitudeGain, 0.0f, 1.0f);
		}
	}

	SmoothedAmplitude = FMath::FInterpTo(SmoothedAmplitude, TargetAmplitude, DeltaTime, AmplitudeInterpSpeed);
	if (SmoothedAmplitude < 0.002f && TargetAmplitude <= 0.0f)
	{
		SmoothedAmplitude = 0.0f;
	}

	if (FMath::Abs(SmoothedAmplitude - LastBroadcastAmplitude) >= 0.01f || (SmoothedAmplitude == 0.0f && LastBroadcastAmplitude != 0.0f))
	{
		LastBroadcastAmplitude = SmoothedAmplitude;
		OnVoiceAmplitudeChanged.Broadcast(SmoothedAmplitude);
	}

	const bool bNowSpeaking = !bIsSelfMuted && (SmoothedAmplitude >= SpeakingIndicatorThreshold || bTalkerActive);
	if (bNowSpeaking != bIsSpeaking)
	{
		bIsSpeaking = bNowSpeaking;
		OnSpeakingStateChanged.Broadcast(bIsSpeaking);
		BP_OnSpeakingStateChanged(bIsSpeaking);
	}
}

void UScrubbyVoiceChatComponent::UpdateLocalGhostNoiseReporting()
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled() || !bEnableGhostHearing)
	{
		return;
	}

	if (VoiceChannel != EScrubbyVoiceChannel::ProximityAlive || bIsSelfMuted || !bLastTransmittingState)
	{
		return;
	}

	if (SmoothedAmplitude < GhostWhisperSafeThreshold)
	{
		return;
	}

	if (bSuppressGhostNoiseDuringVoiceCasting && IsVoiceCastingActivelyChanting())
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if ((Now - LastClientLoudnessSendTime) < static_cast<double>(GhostNoiseReportInterval))
	{
		return;
	}

	LastClientLoudnessSendTime = Now;
	Server_ReportVoiceLoudness(SmoothedAmplitude);
}

bool UScrubbyVoiceChatComponent::IsVoiceCastingActivelyChanting() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}

	if (const UVoiceCastingComponent* CastingComp = Owner->FindComponentByClass<UVoiceCastingComponent>())
	{
		const EVoiceChantPhase Phase = CastingComp->GetReplicatedChantState().Phase;
		return Phase == EVoiceChantPhase::Chanting || Phase == EVoiceChantPhase::Casting;
	}

	return false;
}

UScrubbyVoiceChatSubsystem* UScrubbyVoiceChatComponent::GetVoiceChatSubsystem() const
{
	const UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UScrubbyVoiceChatSubsystem>() : nullptr;
}

APlayerController* UScrubbyVoiceChatComponent::GetLocalOwningController() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwnerPawn || !OwnerPawn->IsLocallyControlled())
	{
		return nullptr;
	}

	APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
	return (PC && PC->IsLocalController()) ? PC : nullptr;
}

void UScrubbyVoiceChatComponent::RefreshAllServerChannelMuteRules(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	struct FPlayerVoiceSlot
	{
		APlayerController* PC = nullptr;
		FUniqueNetIdRepl NetId;
		EScrubbyVoiceChannel Channel = EScrubbyVoiceChannel::ProximityAlive;
	};

	TArray<FPlayerVoiceSlot> Slots;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC) || !IsValid(PC->PlayerState) || !PC->PlayerState->GetUniqueId().IsValid())
		{
			continue;
		}

		FPlayerVoiceSlot Slot;
		Slot.PC = PC;
		Slot.NetId = PC->PlayerState->GetUniqueId();
		if (const APawn* Pawn = PC->GetPawn())
		{
			if (const UScrubbyVoiceChatComponent* VoiceComp = Pawn->FindComponentByClass<UScrubbyVoiceChatComponent>())
			{
				Slot.Channel = VoiceComp->GetVoiceChannel();
			}
		}
		Slots.Add(MoveTemp(Slot));
	}

	for (const FPlayerVoiceSlot& Listener : Slots)
	{
		for (const FPlayerVoiceSlot& Speaker : Slots)
		{
			if (Listener.PC == Speaker.PC)
			{
				continue;
			}

			// Dead spectators talk globally to other dead spectators; alive players cannot hear dead players.
			const bool bShouldGameplayMute = (Speaker.Channel == EScrubbyVoiceChannel::DeadSpectator)
				&& (Listener.Channel != EScrubbyVoiceChannel::DeadSpectator);

			if (bShouldGameplayMute)
			{
				Listener.PC->GameplayMutePlayer(Speaker.NetId);
			}
			else
			{
				Listener.PC->GameplayUnmutePlayer(Speaker.NetId);
			}
		}
	}
}
