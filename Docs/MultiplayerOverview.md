# How Multiplayer Works in ScrubbyBooGame (And How Every System Connects)

> **Audience:** Written so **anyone on the team** (artists, designers, non-programmers) can understand how everything works together, while giving **engineers and technical designers** the real Unreal Engine 5.6 C++ classes, replication rules, and cross-system hooks under the hood.  
> For the low-level C++ API tables and Blueprint handover log, see [MultiplayerArchitecture.md](MultiplayerArchitecture.md).

---

## 1. The Big Picture: "Host as Referee, Clients as Players"

ScrubbyBooGame uses Unreal Engine 5.6's **Listen Server** multiplayer model:

- **In Plain English:**  
  When you click **Host Game**, your PC runs **both** your own player screen *and* the invisible **Referee (Server)**. When your friends join, their PCs are **Clients** — they send button presses and voice to the Referee, and the Referee tells everyone what actually happened so nobody sees two different realities (like two people holding the same mop, or a ghost chasing Player 1 on one screen and Player 2 on another).
- **For Engineers:**
  - **Server Authority (`HasAuthority()`)**: All gameplay truth — who owns an item, how much stain is left, whether a spell succeeded, ghost AI state, ragdoll knockouts, and voice channel muting — is decided on the server.
  - **Replicated Properties (`UPROPERTY(ReplicatedUsing = OnRep_*)`)**: Persistent state lives on replicated variables so late-joiners and remote machines always match. On the Listen Server host, mutating code explicitly calls `OnRep_*()` right after updating state (**Listen-Server Parity**), because Unreal does not automatically fire `OnRep_` locally on the server.
  - **RPCs (`Server_`, `Client_`, `Multicast_`)**:
    - `Server_*` (`Reliable` for gameplay requests, `Unreliable` for 35 Hz transform/loudness streams) sends local player intent to the Referee.
    - `NetMulticast` (`Unreliable`) triggers one-shot cosmetics (sparks, bonk sounds, jump-scares) on all nearby machines.
  - **Local-Only Guards (`IsLocallyControlled()` / `IsLocalController()`)**: Microphone capture, Whisper AI, Enhanced Input, cameras, and UMG HUDs only run on the machine actually playing that character.

```mermaid
flowchart TD
    Host["Listen Server Host PC (Referee + Player 1)"]
    Client["Client PC (Player 2..6)"]

    subgraph Core["Session & Lobby (Multiplayer/)"]
        Sess["UScrubbySessionSubsystem (Find / Host / Join)"]
        Lobby["Lobby GameMode / GameState / PlayerState"]
    end

    subgraph Pawn["Each Player Character (BP_PlayerFoundation / AScrubbyPlayerBase)"]
        Phys["UScrubbyPlayerPhysicsComponent (Head Look & Wobble)"]
        Grab["UScrubbyGrabSyncComponent (2-Hand Grab & Swings)"]
        Cast["UVoiceCastingComponent (Voice Spells + Local Whisper)"]
        Chat["UScrubbyVoiceChatComponent (3D Proximity Voice)"]
    end

    subgraph World["Shared World Systems"]
        Clean["Cleaning System (Stains, Cobwebs, Trash Bins)"]
        Ghost["Ghost AI (AScrubbyGhostCharacter + Gaze)"]
    end

    Sess --> Lobby
    Lobby -->|"ServerTravel"| Host
    Host <-->|"Replicated State & RPCs"| Client
    Host --- Pawn
    Grab <-->|"IScrubbyGrabbableInterface"| Clean
    Grab -->|"IScrubbyImpactableInterface (Bonk / Stun)"| Ghost
    Grab -->|"IScrubbyImpactableInterface (Ally Bonk)"| Phys
    Phys -->|"OnRagdollStateChanged (Drop & Fizzle)"| Grab
    Phys -->|"OnRagdollStateChanged (Interrupt Chant)"| Cast
    Cast -->|"ReportGhostNoise"| Ghost
    Chat -->|"ReportGhostNoise (Suppressed while Chanting)"| Ghost
```

---

## 2. Joining Together: Sessions & the Walkable 3D Lobby (`Multiplayer/`)

### In Plain English
1. **Main Menu**: The host creates a room (or friends search LAN / type a Direct IP to join).
2. **Walkable 3D Lobby**: Everyone spawns inside a physical 3D waiting room where they can walk around, talk over 3D proximity voice, and toggle **Ready**.
3. **Match Start & Lockout**: Once everyone is Ready (or the host solo-tests), the host starts the match. The room locks so random players can't join mid-horror-run, and everyone travels smoothly together into the match map.

### Under the Hood
- **Networking Backend**: Defaults to `OnlineSubsystemNull` (zero-config LAN and PIE Listen Server testing) with a commented Steam AppID `480` block in `Config/DefaultEngine.ini` ready to flip to `OnlineSubsystemSteam`.
- **Session Lifecycle (`UScrubbySessionSubsystem`)**: A `UGameInstanceSubsystem` that creates, searches, joins, locks (`LockSessionForMatch()`), and destroys sessions, handles Direct IP joins, and catches network/travel failures cleanly.
- **Walkable 3D Lobby**:
  - `AScrubbyLobbyGameMode` enforces max lobby slots (`MaxLobbyPlayers = 6`), blocks late joiners in `PreLogin()` once travel starts, and runs `ServerTravel` (`SeamlessTravel` supported).
  - `AScrubbyLobbyGameState` replicates room name, player list, and `bMatchStarting` to UMG widgets (`OnLobbyPlayersChanged`, `OnMatchStarting`).
  - `AScrubbyLobbyPlayerState` replicates `bIsLobbyReady` and `bIsLobbyHost` (preserving state across `CopyProperties` during travel).
  - `AScrubbyLobbyPlayerController` exposes `RequestSetLobbyReady`, `RequestToggleLobbyReady`, and `RequestStartMatch` over `Server_*` RPCs.

---

## 3. How Each Gameplay System Works & Connects

### A. Player Body, Physics & Ragdoll (`Systems/Player/`)
- **In Plain English:**  
  Gives every player that goofy, wobbly R.E.P.O.-style upper body — your head turns slightly behind your camera, your spine wobbles softly when breathing and flops when jumping, and if someone whacks you hard with a mop, your whole body goes full ragdoll across everyone's screen before smoothly standing back up.
- **Under the Hood:**
  - `AScrubbyPlayerBase` is the thin `UCLASS(Abstract, Blueprintable)` C++ base for `BP_PlayerFoundation` (zero forced meshes/cameras so Blueprint artists keep full visual control).
  - `UScrubbyPlayerPhysicsComponent` manages `UPhysicalAnimationComponent` safely on both the owner and remote **Simulated Proxies** (`GetSmoothedHeadLookRotation()`, `GetCurrentFlopAlpha()`).
  - `AScrubbyPlayerBase::ServerEnterRagdoll()` / `ServerExitRagdoll()` decouples the skeletal mesh safely during knockout, syncs capsule position, blends the local camera from 3rd-person orbit back to 1st-person over `RagdollGetUpDuration`, and fires `OnRagdollStateChanged`.
- **Links to Other Systems:**
  - **→ Grab System**: Entering ragdoll (when `bDropItemsOnRagdoll = true`) or unpossessing (`bDropAllOnUnpossess = true`) forces the server to drop all held tools/items immediately.
  - **→ VoiceCasting**: `UVoiceCastingComponent` subscribes to `OnRagdollStateChanged`; getting knocked down mid-chant immediately fizzles the spell on the server and shuts off the player's local Whisper mic.

---

### B. Grabbing, Carrying & Tool Impacts (`Systems/Grab/` + `Shared/`)
- **In Plain English:**  
  Players can pick up mops, brooms, garbage, or props in their Left or Right hand (or physics-drag heavy objects). The server guarantees two players can't accidentally clone the same item, smoothly moves held objects to match your camera without clipping through walls, lets teammates see your arms holding things, and lets you whack ghosts or bonk your friends!
- **Under the Hood:**
  - `UScrubbyGrabSyncComponent` (on `BP_PlayerFoundation`) sends `Server_RequestGrab` / `Server_RequestRelease` RPCs.
  - `UScrubbyGrabRegistrySubsystem` (`UWorldSubsystem`) tracks authoritative ownership per actor so single-holder items stay locked while multi-player props (`AllowsMultiPlayerGrab()`) allow shared carrying.
  - Held items stream at **35 Hz** (`SubmitLocalHeldActorTransform` / `SubmitLocalPhysicsDragTarget`) while the server drives the authoritative physics/transform (`bDriveHeldActorTransformOnServer`).
  - Remote players read `GetHandState()` and `COND_SkipOwner`-replicated `GetHandIKContact()` to drive `ABP_PlayerGrabIK` arms without waiting on heavy bone replication.
  - **3-Point Swing Sweep & Jitter Filter**: Tracks full tool shaft velocity (`MinSwingArcDistance`) so mouse micro-jitters don't fake swings, gently nudging allies on slow brushes (`ServerApplySoftBrushJiggle`), knocking them back on medium bonks (`ApplyUpperBodyBonkImpulse`), and ragdolling them on big swings.
- **Links to Other Systems:**
  - **→ Cleaning System (`IScrubbyGrabbableInterface`)**: Grabbing a mop/broom calls `OnServerGrabbed` / `OnServerScrubInputChanged` so tools know who holds them and when scrub input (`F`) is active.
  - **→ Ghost AI & Players (`IScrubbyImpactableInterface`)**: Fast swung items invoke `OnServerToolSwingImpact` — knocking allies into physics whiplash/ragdoll (`AScrubbyPlayerBase`) or knocking back & stunning ghosts (`AScrubbyGhostCharacter::StunGhost`).

---

### C. Co-op Cleaning & Shared Progress (`Systems/Cleaning/`)
- **In Plain English:**  
  Every stain on the floor, cobweb on the ceiling, and piece of trash belongs to the whole team. You can scrub stains together with mops/brooms or toss garbage into bins, and everyone's HUD progress bar updates together in real time.
- **Under the Hood:**
  - Thin replicated C++ bases (`AScrubbyCleaningToolBase`, `AScrubbyCleanableBase`, `AScrubbyGarbageBinBase`, `AScrubbyCleaningTaskManagerBase`) pair with modular components (`UScrubbyCleaningToolComponent`, `UScrubbyCleanableComponent`, `UScrubbyCleaningProgressComponent`).
  - Cleaning ticks strictly on the server via overlap timers (`bAlwaysRelevant` on the task manager so progress stays synced everywhere).
  - `UScrubbyCleaningProgressComponent` scans cleanables at `BeginPlay` and replicates `FScrubbyCleaningProgress` (`OnCleaningProgressUpdated`, `OnAllCleaningCompleted`) to every player's `WBP_CleaningTask` HUD.
- **Links to Other Systems:**
  - **→ Grab System**: Cleaning tools implement `IScrubbyGrabbableInterface`, and garbage bins defer restoring pawn collision after release so dropped items never launch the player across the room.

---

### D. Ghost AI Monsters (`Systems/AI/`)
- **In Plain English:**  
  Monsters patrol rooms, listen for footsteps, dropped tools, talking, or spell chanting, and chase the closest visible player. They perform anti-spam jump-scares, wind up 3-phase attacks (`Warning → Hit → Recovery`) so players can dodge or bonk-stun them, and "Weeping Angel" variants freeze in place whenever any teammate is looking at them!
- **Under the Hood:**
  - `AScrubbyGhostCharacter` + `AScrubbyGhostAIController` + `UGhostConfigDataAsset` (`DA_Ghost_*`) + StateTree tasks run the AI brain **100% on the server** (`HasAuthority()`).
  - Replicates lightweight state (`CurrentGhostState`, `CurrentAttackPhase`, `CurrentTarget`) to clients so Blueprints and AnimBPs play visuals/audio identically on Host and Clients (`OnRep_*` listen-server parity).
  - `UGazeDetectionComponent` polls all connected players' cameras server-side (`ECC_Visibility` line traces) and replicates `bIsBeingWatched` to freeze movement and pause animations across all machines simultaneously.
  - `AScrubbyGhostCharacter::ReportGhostNoise(...)` is a static server-only entry point feeding Unreal's `UAISense_Hearing` (`MinHearingLoudness = 0.10` triggers Investigate; `LoudNoiseSprintThreshold = 0.80` triggers Sprint chase).
- **Links to Other Systems:**
  - **← Grab System**: Swung tool impacts hit ghosts via `IScrubbyImpactableInterface` (`StunGhost` + knockback).
  - **← VoiceCasting & VoiceChat**: Both systems feed `ReportGhostNoise` on the server so ghosts literally hunt you by the sound of your voice.

---

### E. Local Voice Spellcasting (`Systems/VoiceCasting/`)
- **In Plain English:**  
  Hold your chant button and speak a spell incantation into your mic (in English, Thai, Japanese, or even custom spells you invented!). Your own PC runs a 100% offline AI (`whisper.cpp`) to read your words in real time — no cloud servers or API keys — and the longer/more accurate your chant, the stronger the spell. Players without mics can use **Hold-to-Cast** or **Typed Chant** fallbacks, and streamers can hide teammates' custom chant text with **Streamer Safe Subtitles**.
- **Under the Hood:**
  - **Client Side (`UVoiceRecognizerSubsystem` + `FWhisperLocalBackend`)**: Captures 16 kHz mono audio, applies adaptive Voice Activity Detection (`FVoiceVAD`), waits a **200 ms post-release tail** so fast syllables aren't clipped, peak-normalizes and silence-pads the buffer, and runs `whisper.cpp` on a background `FPipe` with deterministic parameters.
  - **Hybrid Matching (`FChantFuzzyTracker` + `FVoiceTextNormalizer`)**: Handles EN/TH/JA normalization, Thai soft tone-mark tolerance, Japanese Kanji/Kana `ReadingHint`s, OOV phonetic skeletons, live partial UI previews, and clean `FINAL` re-scoring from token 0.
  - **Server Validation (`UVoiceCastingComponent`)**: Client sends `Server_StartChant`, `Server_ReportChantStep`, and `Server_CompleteChant`. The server validates cooldowns, timing plausibility (`MinPlausibleMsPerToken`), recomputes `FinalSpellPower` authoritatively (preventing client cheating), and spawns the replicated `AScrubbyVoiceSpellBase` (`COND_InitialOnly` cast context).
  - **Persistence**: Custom incantations and Streamer Safe Mode save to `GameUserSettings.ini` and auto-sync to the server on `BeginPlay` (surviving `ServerTravel`).
- **Links to Other Systems:**
  - **→ Ghost AI**: Emits `ReportGhostNoise` scaled between `ChantNoiseLoudness` and `MaxShoutNoiseLoudness` based on mic peak volume.
  - **← Player Ragdoll**: Ragdolling on `AScrubbyPlayerBase` immediately fizzles active chants on the server and stops client mic capture.
  - **↔ VoiceChat**: VoiceChat automatically suppresses its own duplicate Ghost-noise reports while `UVoiceCastingComponent` is in `Chanting` or `Casting`.

---

### F. 3D Proximity Voice Chat (`Systems/VoiceChat/`)
- **In Plain English:**  
  Just like *R.E.P.O.*, you hear teammates' voices coming from their character's head in 3D space — loud up close, fading out over distance, and muffled through walls! Your character's mouth animates live to how loud you talk, yelling attracts nearby ghosts, and if you die, you join a private 2D spectator radio where dead teammates can talk freely while alive players can't hear ghosts or dead chatter.
- **Under the Hood:**
  - **Zero Mic-Lock Coexistence**: Built on Unreal's `UVOIPTalker` + `OnlineSubsystem` (`Null` / `Steam`), while `UScrubbyVoiceChatSubsystem` reads your local mic meter from UE's shared `IOnlineVoice::GetMicrophoneOutput()` tap — never opening a second Windows WASAPI stream alongside `VoiceCasting`.
  - **3D Audio & Occlusion (`UScrubbyVoiceChatComponent` + `UScrubbyVOIPTalker`)**: Attaches each remote talker's audio to the character's `"head"` socket with a built-in fallback `USoundAttenuation` (`250 cm` inner, `2200 cm` falloff, `ECC_Visibility` wall occlusion at `1800 Hz` / `0.45x` volume) or any Blueprint `USoundAttenuation` / `USoundEffectSourcePresetChain`.
  - **Mouth Animation**: Exposes smoothed `GetVoiceAmplitude()` (`0.0–1.0`) and `OnSpeakingStateChanged` for `ABP_Player`.
  - **Dead / Spectator Channel Isolation**: `ServerSetPlayerDead(true)` switches `VoiceChannel` to `DeadSpectator`, turning audio to crisp 2D (`bAllowSpatialization = false`) and using `APlayerController::GameplayMutePlayer()` (`EVoiceBlockReasons::Gameplay`) so alive players cannot hear dead players — without overwriting anyone's manual per-player mute settings (`EVoiceBlockReasons::Muted`).
  - **3-Tier Ghost AI Hearing**: Quiet whispers (`< 0.15`) are safe; normal speech (`0.15–0.65`) triggers Ghost Investigate (`0.25–0.65`); screaming (`>= 0.65`) triggers Ghost Sprint (`0.85–1.50`), rate-limited every `0.4s` server-side.
  - **Settings Persistence**: Open Mic (with noise gate, default) vs. Push-to-Talk, self-mute, master volume, and per-player mute/volume (`0.0–2.0`) persist in `GameUserSettings.ini`.

---

## 4. How Systems Stay Clean & Conflict-Free (`AGENTS.md` Rules)

To keep two developers (and AI assistants) working in parallel without Git merge conflicts:

1. **Component-First & Subsystem-First**: New gameplay features live in self-contained `Source/ScrubbyBooGame/Systems/<Feature>/` folders as `UActorComponent`s or `UGameInstanceSubsystem`/`UWorldSubsystem`s attached to `BP_PlayerFoundation` — never dumped into monolithic `Character` or `GameMode` classes.
2. **Decoupled Contracts (`Shared/`)**: Systems talk across boundaries through thin `UInterface`s (`IScrubbyGrabbableInterface`, `IScrubbyImpactableInterface`), Unreal's built-in `UGameplayStatics::ApplyDamage`, or `BlueprintAssignable` delegates (`OnRagdollStateChanged`, `OnCleaningProgressUpdated`, `OnVoiceSettingsChanged`).
3. **Strict C++ ↔ Blueprint Split**:
   - **C++ owns**: Replication, `HasAuthority()`, `OnRep_*` listen-server parity, RPC validation, physics/grab math, Whisper bridge, and VOIP routing.
   - **Blueprint owns**: Meshes, materials, animations (`ABP_*`), VFX/SFX (`BP_On*` hooks), UMG widgets (`WBP_*`), and tuning `DataAsset`s (`DA_*`).

---

## 5. End-to-End Example: A 10-Second Co-op Chain Reaction

Here is how **6 different systems** coordinate automatically during one chaotic moment in a match:

```mermaid
sequenceDiagram
    actor P1 as "Player 1 (Host)"
    actor P2 as "Player 2 (Client)"
    participant Chat as "VoiceChat (3D + Ghost Hearing)"
    participant Ghost as "Ghost AI (Server)"
    participant Cast as "VoiceCasting (Local Whisper + Server)"
    participant Grab as "GrabSync + PlayerPhysics"

    P2->>Chat: Screams "GHOST BEHIND US!" into mic (Amp = 0.90)
    Chat-->>P1: Plays 3D muffled voice from P2's head socket
    Chat->>Ghost: Server_ReportVoiceLoudness -> ReportGhostNoise(Loudness 1.3)
    Ghost-->>P1: Replicates CurrentGhostState = Chasing (Sprints at P2)
    Ghost-->>P2: Replicates CurrentGhostState = Chasing

    P1->>Cast: Holds Chant and says "Fireball!" (Whisper + 200ms tail)
    Note over Chat,Cast: VoiceChat suppresses duplicate Ghost noise while P1 is Chanting
    P2->>Grab: Swings mop wildly at Ghost, accidentally clips P1!
    Grab->>P1: ServerEnterRagdoll() -> drops mop + fires OnRagdollStateChanged(true)
    P1->>Cast: Ragdoll interrupts active chant -> Fizzles & stops local mic
    Grab->>Ghost: Mop tip hits Ghost -> StunGhost() -> Ghost pauses Stunned!
```

---

## 6. Quick Reference Map

| Folder | Plain-English Role | Key C++ Classes | Links With |
| :--- | :--- | :--- | :--- |
| `Multiplayer/` | Find/join rooms, walkable lobby, Ready-Up, match lock | `UScrubbySessionSubsystem`, `AScrubbyLobbyGameMode`, `AScrubbyLobbyGameState`, `AScrubbyLobbyPlayerState`, `AScrubbyLobbyPlayerController` | All match systems via `ServerTravel` |
| `Systems/Player/` | Wobbly upper body, head-look, full ragdoll + get-up | `AScrubbyPlayerBase`, `UScrubbyPlayerPhysicsComponent` | Grab (drop on ragdoll), VoiceCasting (interrupt on ragdoll) |
| `Systems/Grab/` | 2-hand grab/drag, 35 Hz sync, anti-clip, tool swings | `UScrubbyGrabSyncComponent`, `UScrubbyGrabRegistrySubsystem` | Cleaning (`IScrubbyGrabbableInterface`), Ghost & Player (`IScrubbyImpactableInterface`) |
| `Systems/Cleaning/` | Stains, cobwebs, trash bins, shared team progress | `UScrubbyCleanableComponent`, `UScrubbyCleaningToolComponent`, `UScrubbyCleaningProgressComponent`, `AScrubby*Base` | Grab (`IScrubbyGrabbableInterface`), UMG HUD |
| `Systems/AI/` | Patrol, sight/gaze-freeze, hearing, jump-scares, attacks | `AScrubbyGhostCharacter`, `AScrubbyGhostAIController`, `UGhostConfigDataAsset`, `UGazeDetectionComponent` | Grab (bonk-stun), VoiceCasting & VoiceChat (`ReportGhostNoise`) |
| `Systems/VoiceCasting/` | Offline Whisper spellcasting + No-Mic & Streamer modes | `UVoiceRecognizerSubsystem`, `UVoiceCastingComponent`, `AScrubbyVoiceSpellBase`, `FChantFuzzyTracker` | Player (`OnRagdollStateChanged`), Ghost (`ReportGhostNoise`), VoiceChat (noise dedup) |
| `Systems/VoiceChat/` | 3D proximity voice, wall occlusion, mouth anim, dead chat | `UScrubbyVoiceChatSubsystem`, `UScrubbyVoiceChatComponent`, `UScrubbyVOIPTalker` | Ghost (`ReportGhostNoise`), VoiceCasting (chant check), `ABP_Player` |
