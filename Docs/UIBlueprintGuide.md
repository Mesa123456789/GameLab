# ScrubbyBooGame — Blueprint UMG & Lobby Interaction Guide

This guide explains how to build custom, art-ready **UMG Widget Blueprints (`WBP_*`)** and **`[E]`-key interactable Lobby Stations** on top of ScrubbyBooGame's replicated C++ foundation.

---

## 1. Architecture & Art-Team Tips

- **Why Blueprint UMG + C++ Backend works best**:
  - **C++ owns** networking, server validation, Coins/SaveGame, Loadout replication, and gameplay delegates.
  - **Blueprint UMG owns** layout, art, fonts, animations, colors, icons, and SFX.
  - Your UI artist can freely restyle widgets or rearrange layouts without touching C++ or breaking multiplayer sync.
- **Keep Designer Layout Clean**:
  - Name important widgets clearly (`Txt_Coins`, `Bar_CleanProgress`, `Box_ShopItems`, `Overlay_QTE`) and tick **Is Variable** only on widgets the Graph updates.
  - Prefer **Event-Driven Updates** (bind to `OnCleaningProgressUpdated`, `OnMissionLoadoutChanged`, `OnProgressionDataChanged`, `OnDurabilityChanged`, `OnVoiceFeedbackChanged`, etc.) over `Event Tick` polling wherever possible.
  - Use **Sub-Widgets for dynamic lists** (for example, `WBP_ShopItemRow` inside a `ScrollBox` / `VerticalBox` in `WBP_LobbyShop`) so row styling can be edited in one asset.

---

## 2. How to Build `[E]`-Key Interactable Lobby Stations (`Lvl_Lobby.umap`)

Place these three Blueprints in `Content/ScrubbyBoo/Blueprints/Multiplayer/` and drag them into `Lvl_Lobby.umap`:

| Station Blueprint | Parent Class | Who Can Interact | Display / Widget |
| :--- | :--- | :--- | :--- |
| `BP_EquipmentRack` | `ScrubbyEquipmentRackBase` | Server + All Clients (`[E]`) | Opens `WBP_LobbyShop` |
| `BP_JobBoard` | `Actor` | **Host Only** (`[E]`) | Opens `WBP_JobBoard` + shows `WBP_JobBoardWorldDisplay` on 3D `Widget` Component |
| `BP_Locker` | `Actor` | Server + All Clients (`[E]`) | Opens `WBP_Locker` |
| `BP_LobbyStartPlatform` | `ScrubbyLobbyStartPlatformBase` | Automatic Overlap (All Players) | Shows `WBP_StartPlatformDisplay` on 3D `Widget` Component |

### Step A: Components (Same Pattern for All 3 Stations)
1. Add your station **Static Mesh** (e.g., shelf, corkboard, locker).
2. Add a **Box Collision** (`InteractTrigger`) around the front of the station (e.g., Box Extent `120 x 120 x 120`, Collision Preset: `OverlapAllDynamic` or `Trigger`).
3. Add a **Text Render** (`PromptText`) positioned above the mesh (`Z = +110`), Text = `"Press [E]"`, **Visible = false** by default.

### Step B: Reusable `[E]` Interaction Event Graph (Per `[E]` Station BP)
1. **Local Overlap Enter (`On Component Begin Overlap (InteractTrigger)`)**:
   - `Other Actor` -> `Cast To Pawn` -> check `Is Locally Controlled` (**True** branch only, so other multiplayer clients do not trigger your UI!).
   - `Get Controller` -> `Cast To ScrubbyLobbyPlayerController` -> store as variable `LobbyPC` *(and `PlayerController`)*.
   - **On `BP_JobBoard` ONLY (Host-Only Interaction)**: add a `Branch` checking **`LobbyPC -> Is Local Lobby Host()`** (`True` only!). Clients will never see `"Press [E]"` or open `WBP_JobBoard` — they only read the 3D world-space `Widget` Component on the board!
   - Call `Enable Input` (`Target = Self`, `Player Controller = LobbyPC`).
   - Call `PromptText -> Set Visibility (true)`.
2. **Local Overlap Exit (`On Component End Overlap (InteractTrigger)`)**:
   - `Other Actor` -> `Cast To Pawn` -> check `Is Locally Controlled`.
   - `Get Controller` -> `== LocalPC` (**True** branch):
     - If `ActiveWidget` is valid & `Is In Viewport`: call your helper function `CloseStationUI()`.
     - Call `Disable Input` (`Target = Self`, `Player Controller = LocalPC`).
     - Set `LocalPC = None` and `PromptText -> Set Visibility (false)`.
3. **Key Event `E` (`Pressed`)** *(Select the `E` node -> Details -> untick `Consume Input` if needed, or keep ticked while overlapping)*:
   - If `ActiveWidget` is valid AND `Is In Viewport` -> call `CloseStationUI()`.
   - Else -> call `OpenStationUI()`.
4. **`OpenStationUI` helper**:
   - `Is Valid (LocalPC)` -> `Create Widget (Class = WBP_LobbyShop / WBP_JobBoard / WBP_Locker, Owning Player = LocalPC)` -> save in `ActiveWidget` -> `Add to Viewport`.
   - `Set Input Mode Game and UI` (`Player Controller = LocalPC`, `In Widget to Focus = ActiveWidget`). *(Using `Game and UI` lets `E` toggle the menu closed cleanly too.)*
   - `Set Show Mouse Cursor (true)` on `LocalPC`.
5. **`CloseStationUI` helper**:
   - If `Is Valid (ActiveWidget)` -> `ActiveWidget -> Remove from Parent` -> set `ActiveWidget = None`.
   - If `Is Valid (LocalPC)`:
     - `Set Input Mode Game Only` (`Player Controller = LocalPC`).
     - `Set Show Mouse Cursor (false)`.
6. **Note on `Close` Button Inside Any Lobby Widget**:
   - On `Btn_Close -> On Clicked`: `Get Owning Player` -> `Set Input Mode Game Only` -> `Set Show Mouse Cursor (false)` -> `Remove from Parent`.

---

## 3. Lobby UI #1: `WBP_LobbyShop` + `WBP_ShopItemRow`

### Prerequisite Setup in Editor
1. Create DataAsset of class **`ScrubbyShopCatalogDataAsset`** (e.g., `DA_ShopCatalog`).
2. Populate `Items` (`FScrubbyShopItemDefinition`):
   - `ItemId` (`FName`, e.g., `Mop_Lv2`, `Mop_Lv3`, `Broom_Lv2`)
   - `DisplayName` (`FText`)
   - `Cost` (`int32` Coins)
   - `ItemActorClass` (`BP_Mop`, `BP_CobwebBroom`, etc.)
   - `MaxPerMission` (`int32`)
   - `ToolLevelOverride` (`1..3`, or `0` to keep actor default)
3. Open `GM_Lobby` (`ScrubbyLobbyGameMode` subclass) -> Details -> **Shop -> Shop Catalog** -> assign `DA_ShopCatalog`.

### Layout Suggestions
- **`WBP_LobbyShop`**:
  - Top bar: Title + `Txt_Coins` (`TextBlock`) + `Btn_Close`.
  - Body: `ScrollBox_Catalog` containing dynamically spawned `WBP_ShopItemRow` widgets.
- **`WBP_ShopItemRow`**:
  - Expose two `Instance Editable` + `Expose on Spawn` variables: `ItemDef` (`FScrubbyShopItemDefinition`) and `OwningShop` (`WBP_LobbyShop` optional).
  - Widgets: `Txt_ItemName`, `Txt_Cost`, `Txt_StorageCount`, `Txt_TruckLoadoutCount` (shows e.g. `1 / 4`), `Btn_Buy`, `Btn_AddToTruck`, `Btn_RemoveFromTruck`.

### Exact C++ Bindings (`WBP_LobbyShop`)
1. **On `Event Construct`**:
   - Cast `Get Game State` to `AScrubbyLobbyGameState` -> store `LobbyGS`.
   - Cast `Get Owning Player State` to `AScrubbyLobbyPlayerState` -> store `LobbyPS`.
   - Cast `Get Owning Player` to `AScrubbyLobbyPlayerController` -> store `LobbyPC`.
   - Bind `LobbyGS -> OnMissionLoadoutChanged` -> `RefreshShop()`.
   - Bind `LobbyPS -> OnProgressionDataChanged` -> `RefreshShop()`.
   - Call `RefreshShop()`.
2. **In `RefreshShop()`**:
   - Update `Txt_Coins`: `LobbyPS -> Get Coins()`.
   - `ScrollBox_Catalog -> Clear Children`.
   - `LobbyGS -> Get Shop Catalog()` -> loop `Items`:
     - Spawn `WBP_ShopItemRow`, pass `ItemDef`, and add to `ScrollBox_Catalog`.
3. **Inside `WBP_ShopItemRow` (`RefreshRow` / `Construct`)**:
   - **In Storage**: `LobbyGS -> Get Available Storage Count For Player(LobbyPS, ItemDef.ItemId)`.
   - **In Team Loadout**: `LobbyGS -> Get Total Loadout Count For Item(ItemDef.ItemId)` vs `ItemDef.MaxPerMission`.
   - **Your Contributed Count**: `LobbyGS -> Get Player Loadout Count For Item(LobbyPS->GetPlayerId(), ItemDef.ItemId)`.
   - Enable/Disable buttons:
     - `Btn_Buy`: enabled when `LobbyPS->GetCoins() >= ItemDef.Cost`.
     - `Btn_AddToTruck`: enabled when `StorageCount > 0` AND `TotalLoadout < ItemDef.MaxPerMission`.
     - `Btn_RemoveFromTruck`: enabled when `MyLoadoutCount > 0`.
4. **Button Click Calls (on `AScrubbyLobbyPlayerController`)**:
   - `Btn_Buy -> On Clicked`: `LobbyPC -> RequestBuyShopItem(ItemDef.ItemId)`
   - `Btn_AddToTruck -> On Clicked`: `LobbyPC -> RequestAddItemToLoadout(ItemDef.ItemId)`
   - `Btn_RemoveFromTruck -> On Clicked`: `LobbyPC -> RequestRemoveItemFromLoadout(ItemDef.ItemId)`
   - *(Note: `AScrubbyEquipmentRackBase` also exposes `GetShopCatalog()`, `RequestBuyItemForPlayer()`, `RequestAddToLoadoutForPlayer()`, `RequestRemoveFromLoadoutForPlayer()` if you prefer routing through the rack actor.)*

---

## 4. Lobby UI #2: `WBP_JobBoard` (Host Modal) + `WBP_JobBoardWorldDisplay` (3D World Screen)

### A. `WBP_JobBoard` (Host-Only `[E]` Modal for Picking Map & Difficulty)
*(Ready & Match Launch are handled physically by **`BP_LobbyStartPlatform`** below, so `WBP_JobBoard` only needs Map, Difficulty, and Close!)*

#### Suggested Widgets
- `Txt_SelectedMap`, `Txt_SelectedDifficulty`
- Map buttons (e.g., `Btn_Map_Main`, `Btn_Map_Test`)
- Difficulty buttons (`Btn_Diff_Easy`, `Btn_Diff_Normal`, `Btn_Diff_Hard`)
- `Btn_Close`

#### Exact C++ Bindings
1. **On `Event Construct`**:
   - Cache `LobbyGS` (`AScrubbyLobbyGameState`) and `LobbyPC` (`AScrubbyLobbyPlayerController`).
   - Bind `LobbyGS -> On Job Selection Changed` -> **`RefreshJobBoard()`**.
   - Call **`RefreshJobBoard()`**.
2. **In `RefreshJobBoard()`**:
   - Map: `LobbyGS -> Get Selected Map Path()`
   - Difficulty: `LobbyGS -> Get Selected Difficulty()` (`EScrubbyMissionDifficulty`: `Easy`, `Normal`, `Hard`)
3. **Button Click Calls**:
   - Map button: `LobbyPC -> Request Set Job Selection("/Game/ScrubbyBoo/Maps/Lvl_Main", LobbyGS->GetSelectedDifficulty(), 0)`
   - Difficulty button: `LobbyPC -> Request Set Job Selection(LobbyGS->GetSelectedMapPath(), EScrubbyMissionDifficulty::Hard, 0)`
   - `Btn_Close`: `Set Input Mode Game Only` -> `Set Show Mouse Cursor (false)` -> `Remove from Parent`.

### B. `WBP_JobBoardWorldDisplay` (3D `Widget` Component Visible to Clients)
Place a **`Widget` Component** on `BP_JobBoard` (`Widget Class = WBP_JobBoardWorldDisplay`, Space = `World`) so all clients walking up to the board see the current mission settings without opening any menu.

1. **Designer**: Add `Txt_WorldMap` and `Txt_WorldDifficulty` (and optional `Txt_LobbyPlayers`).
2. **Graph (`Event Construct`)**:
   - `Get Game State` -> `Cast To ScrubbyLobbyGameState` -> cache `LobbyGS`.
   - Bind `LobbyGS -> On Job Selection Changed` -> **`RefreshDisplay`**.
   - Call **`RefreshDisplay`** immediately: update `Txt_WorldMap` (`Get Selected Map Path`) and `Txt_WorldDifficulty` (`Get Selected Difficulty`).

---

## 5. Lobby Start Platform: `BP_LobbyStartPlatform` + `WBP_StartPlatformDisplay`

Everyone (including the Host) steps onto this physical platform to mark Ready automatically and trigger the match countdown.

### Step A: Setup `BP_LobbyStartPlatform`
1. Create Blueprint Class inheriting **`ScrubbyLobbyStartPlatformBase`** (`BP_LobbyStartPlatform`).
2. Add your **Platform Mesh** (e.g., exit mat, truck ramp, glowing pad).
3. Select inherited **`PlatformTrigger`** (`BoxComponent`) and resize its Box Extent to cover your pad area.
4. Set **`Countdown Duration Seconds`** in Class Defaults (default **`5.0`** seconds). If anyone steps off or a new player joins, the countdown cancels immediately.
5. Add a **`Widget` Component** (`Space = World`) above/beside the platform and set `Widget Class = WBP_StartPlatformDisplay`.

### Step B: Build `WBP_StartPlatformDisplay`
1. **Designer**: Add `Txt_ReadyStatus` (e.g., `"Stand on Pad: 1 / 2 Ready"`) and `Txt_Countdown` / `Bar_Countdown`.
2. **Graph (`Event Construct`)**:
   - `Get Game State` -> `Cast To ScrubbyLobbyGameState` -> save as `LobbyGS`.
   - Bind `LobbyGS -> On Lobby Players Changed` -> Custom Event **`RefreshOccupancy`**:
     - Read `LobbyGS -> Get Ready Player Count()` and `LobbyGS -> Get Total Player Count()` -> format `"Ready on Platform: {Ready} / {Total}"`.
   - Bind `LobbyGS -> On Start Countdown Changed (bIsActive, RemainingSeconds, TotalDuration)`:
     - If `bIsActive` is `true`: show `"Launching in {RemainingSeconds}s..."` and set `Bar_Countdown` percent to `RemainingSeconds / TotalDuration`.
     - If `bIsActive` is `false`: show `"Waiting for all players on platform..."` and hide countdown bar.
   - Call both updates once on `Event Construct` using `LobbyGS -> Is Start Countdown Active()` and `Get Start Countdown Remaining Seconds()` so late-joiners see the live state immediately.

---

## 6. Lobby UI #3: `WBP_Locker`

### Suggested Widgets
- `Txt_SelectedColor`
- Color swatch buttons (`0`, `1`, `2`, `3`, `4`, `5`, etc.)
- `Btn_Close`

### Exact C++ Bindings
1. **On `Event Construct`**:
   - Cache `LobbyPS` (`AScrubbyLobbyPlayerState`) & `LobbyPC` (`AScrubbyLobbyPlayerController`).
   - Bind `LobbyPS -> OnProgressionDataChanged` -> `RefreshLocker()`.
   - Call `RefreshLocker()`.
2. **In `RefreshLocker()`**:
   - Read current index via `LobbyPS -> Get Outfit Color Index()` to highlight the active swatch.
3. **Button Click Calls**:
   - Each swatch button `i`: `LobbyPC -> RequestSetOutfitColor(i)`
   - *(Replicates `SelectedOutfitColorIndex` to all clients via `AScrubbyLobbyPlayerState::OnProgressionDataChanged` so you can also update the character material in Blueprint!)*

---

## 7. Match HUD: `WBP_MatchHUD`

### How to Spawn & Clean Up `WBP_MatchHUD`
1. Open **`BP_PlayerFoundation`** (inherits `AScrubbyPlayerBase`).
2. Override **`Event BP_OnLocalPlayerReady (LocalController)`**:
   - First check if we are in the Lobby: `Get Game State` -> `Cast To ScrubbyLobbyGameState`.
   - On **Cast Failed** (meaning we are in a Mission / Sandbox map):
     - `Create Widget (Class = WBP_MatchHUD, Owning Player = LocalController)`
     - Store in `HUDWidget` -> `Add to Viewport`.
3. On **`Event End Play`** (or `Event Unpossessed`):
   - If `Is Valid (HUDWidget)` -> `HUDWidget -> Remove from Parent`.

### Exact C++ Bindings Inside `WBP_MatchHUD`

#### A. Cleaning Progress & Dirt Counts
- Obtain component once in `Construct`: `UScrubbyCleaningProgressComponent::FindInWorld(Self)`.
- Bind **`OnCleaningProgressUpdated (Progress)`** and read initial value with **`GetCleaningProgress()`** (`FScrubbyCleaningProgress`):
  - `WeightedCompletedPercent` (`float`, `[0..100]`) -> divide by `100.0` for `UProgressBar`
  - `StainRemaining` / `StainTotal`
  - `CobwebRemaining` / `CobwebTotal`
  - `GarbageRemaining` / `GarbageTotal`
  - `bAllCompleted` (`bool`) — you can also bind **`OnAllCleaningCompleted`** to play an "Exit Unlocked!" chime/animation.

#### B. Exit Zone & Team Status
- Cast `Get Game State` to **`AScrubbyMissionGameState`**.
- Bind **`OnMissionPhaseChanged (NewPhase)`** and **`OnExitCountChanged (PlayersInExit, AlivePlayers)`**:
  - `GetMissionPhase()` (`EScrubbyMissionPhase`: `WaitingForPlayers`, `InProgress`, `ReadyToExtract`, `Completed`, `Failed`)
  - `IsAllCleaningCompleted()` (`bool`)
  - `GetPlayersInExitCount()` / `GetAlivePlayerCount()` / `GetTotalPlayerCount()`

#### C. 3-Step Durability & Spirit Form
- From `Get Owning Player Pawn`:
  - `Get Component by Class (UScrubbyDurabilityComponent)`:
    - Bind **`OnDurabilityChanged (NewDurability, MaxDurability, Delta)`** -> `GetCurrentDurability()`, `GetMaxDurability()`, `GetDurabilityRatio()`
    - Bind **`OnSoulDetachedChanged (bNewSoulDetached)`** -> `IsSoulDetached()`
  - `Get Component by Class (UScrubbyRevivalComponent)`:
    - Bind **`OnSpiritFormChanged (bInSpiritForm)`** -> `IsInSpiritForm()`, `HasSpiritKnockAvailable()` *(show "Spirit Knock Ready" prompt when in Spirit Form)*

#### D. Voice Casting Cooldown, Hoarse & Feedback Cues
- From `Get Owning Player Pawn -> Get Component by Class (UVoiceCastingComponent)`:
  - Bind **`OnVoiceFeedbackChanged (FeedbackReason)`** (`EVoiceChantFeedbackReason`: `None`, `Detected`, `Casting`, `Hoarse`, `TooLateToInterrupt`) to pop a temporary toast banner.
  - On a slow `0.1s` timer (or only while Hoarse/Cooldown UI is visible):
    - `IsHoarse()` (`bool`) & `GetRemainingHoarseSeconds()` (`float`)
    - `GetRemainingCooldownSeconds()` (`float`)
    - `IsActivelyChanting()` (`bool`)

#### E. Puppet Tug-of-War QTE Bar (Dynamic Overlay)
- Find Puppet ghosts with `UScrubbyPuppetBehaviorComponent` (`Get All Actors of Class (AScrubbyGhostCharacter)` -> `Get Component by Class`) and bind **`OnSkillCheckUpdated (SkillCheckState)`** & **`OnTugResolved (TargetPawn, bPlayerWon)`** *(or poll `GetSkillCheckState()` only while visible)*:
  - `SkillCheckState` (`FScrubbyTugSkillCheckState`):
    - Show QTE panel when `bActive == true` AND `TargetPawn == GetOwningPlayerPawn()`.
    - `CursorPosition` (`0.0..1.0`): needle X position
    - `ZoneStart` & `ZoneEnd` (`0.0..1.0`): success zone highlight
    - `TimeRemaining` (`float`): countdown
  - Player input hook: bind QTE press (e.g. `Space` / action) in `BP_PlayerFoundation` to call **`AScrubbyPlayerBase::SubmitPuppetSkillCheckInput()`**.

#### F. Revival Ritual Bar (Dynamic Overlay)
- On **`AScrubbyDownedBodyBase`**:
  - Bind **`OnRevivalProgressChanged (NormalizedProgress, bIsChanneling)`**, **`OnRevivalCompleted`**, **`OnRevivalInterrupted`**.
  - Or query `GetRevivalProgress()` (`0.0..1.0`) and `IsBeingRevived()` (`bool`) when channeling near a downed teammate.

#### G. Post-Match Results Screen (`Overlay_MissionResults`)
- On **`AScrubbyMissionGameState`**:
  - Bind **`OnMissionEnded (Summary)`** (also check `GetMissionPhase()` == `Completed` or `Failed` on construct in case UI spawns late).
  - Read **`FScrubbyMissionSummary`**:
    - `bSuccess` (`bool`)
    - `EndReason` (`EScrubbyMissionEndReason`: `ExtractedClean`, `AllPlayersSoulDetached`, `TeamAborted`, `HostDisconnected`)
    - `ElapsedSeconds` (`float`)
    - `FinalCleanPercent` (`float`)
    - `TotalFalls` (`int32`)
    - `TotalRevives` (`int32`)
    - `BaseCoinReward` (`int32`)
    - `BonusCoinReward` (`int32`)

---

## 7. 2-Tab Lobby Station (`WBP_LobbyShop`: Shop + Skill Management) & In-Match Skill Cycling

### A. Converting `WBP_LobbyShop` into a 2-Tab Station
1. In **`WBP_LobbyShop`**, add two tab buttons (`Btn_TabShop`, `Btn_TabSkills`) above a **`WidgetSwitcher`** (`Switcher_LobbyTabs`):
   - **Slot `0`**: Your existing Equipment Shop (`ScrollBox_Catalog`).
   - **Slot `1`**: Skill Management (`ScrollBox_Skills` + Right/Bottom Chant Editor panel).
2. Clicking **`Btn_TabShop`** calls `Switcher_LobbyTabs -> Set Active Widget Index (0)`. Clicking **`Btn_TabSkills`** calls `Set Active Widget Index (1)` and refreshes the skill list.

### B. Tab 2 — Skill List (`WBP_SkillRow`)
1. From `Get Owning Player Pawn -> Get Component by Class (UVoiceCastingComponent)` (store as `VoiceComp`):
   - Bind **`OnEquippedSpellsChanged`** -> refresh the rows & active slot summary.
   - Loop **`VoiceComp -> GetAllAvailableSpells()`** -> create **`WBP_SkillRow`** per `UVoiceSpellDefinitionDataAsset` -> add to `ScrollBox_Skills`.
2. Inside **`WBP_SkillRow`** (`Expose on Spawn`: `SpellDef` (`UVoiceSpellDefinitionDataAsset`)):
   - Display **`SpellDef->Icon`**, **`SpellDef->DisplayName`**, and current chant preview (`VoiceComp->GetIncantationLinesForUI(SpellDef->SpellId)`).
   - Check **`VoiceComp->IsSpellEquipped(SpellDef->SpellId)`**:
     - If **False**: `Btn_Equip` shows `"Equip"` (clicking calls **`VoiceComp->EquipSpell(SpellDef->SpellId)`** — automatically swaps Slot 0 when `MaxEquippedSkills == 1`, or fills the next slot when > 1).
     - If **True**: show `"Equipped"` badge + `Btn_Unequip` (clicking calls **`VoiceComp->UnequipSpell(SpellDef->SpellId)`**).
   - Clicking **`Btn_EditChant`** selects `SpellDef` into the right/bottom **Chant Editor** panel (`SelectedSpellId = SpellDef->SpellId`).

### C. Tab 2 — Chant Editor & 1-Take Calibration Panel
- **Load Lines**: call `VoiceComp->GetIncantationLinesForUI(SelectedSpellId, LanguageCode)` and populate a `MultiLineEditableTextBox` (or per-line rows up to `SpellDef->MaxLineCount`, max 8).
- **Save Chant**: split lines into `TArray<FString>` -> call **`VoiceComp->SetCustomIncantationLines(SelectedSpellId, Lines, LanguageCode)`** (saves locally + syncs to server).
- **1-Take Voice Calibration** *(helpful for bilingual/invented spells like `"I shall ผลักคุณ"`)*:
  - Press & hold `Btn_Calibrate`: **`VoiceComp->BeginCalibrateCustomIncantation(SelectedSpellId, FullCustomText, LanguageCode)`**
  - Release `Btn_Calibrate`: **`VoiceComp->EndCalibrateCustomIncantation(true)`**
  - Bind **`VoiceComp->OnCalibrationCompleted`** to show `"Calibrated!"` confirmation.

### D. In-Match Active Skill HUD & Scroll-Wheel Cycling (`BP_PlayerFoundation`)
1. **Scalable Slot Count**:
   - In **`BP_PlayerFoundation` -> `VoiceCastingComponent` -> Details -> `Max Equipped Skills`**:
     - Keep **`1`** for single-skill loadouts (`EquipSpell` replaces the slot cleanly).
     - Set to **`2..8`** later to unlock multi-skill loadouts with Mouse Wheel cycling — **zero UI rewrite needed**.
2. **Mouse Wheel Input (`BP_PlayerFoundation`)**:
   - **Mouse Wheel Up**: `VoiceCastingComponent -> CycleEquippedSpell(-1)`
   - **Mouse Wheel Down**: `VoiceCastingComponent -> CycleEquippedSpell(+1)`
3. **Push-to-Chant Input (`BP_PlayerFoundation`)**:
   - **Pressed**: `VoiceCastingComponent -> BeginActiveSpellChant()` *(instead of hardcoding `"Push"`, casts whichever skill is active!)*
   - **Released**: `VoiceCastingComponent -> EndChant(true)`
4. **In-Match HUD Active Skill Slot (`WBP_MatchHUD`)**:
   - Bind **`VoiceCastingComponent -> OnActiveSpellChanged(ActiveSlotIndex, ActiveSpellId, SpellDefinition)`** (and initialize once on `Construct` via **`GetActiveEquippedSpellDefinition()`**).
   - Update your HUD skill icon & name from `SpellDefinition->Icon` / `SpellDefinition->DisplayName` (hide the slot or show `"No Skill"` if `SpellDefinition` is invalid).

### E. Default Chant Language Dropdown (Synced Across Tab 2 & Settings)
Use the same `ComboBoxString` pattern on **`UVoiceRecognizerSubsystem`** in **both** `WBP_LobbyShop` (above the Chant Editor in Tab 2) and your Settings menu:
1. **`Event Construct`**:
   - **`Clear Options`** on your `ComboBox_Language` (`ComboBoxString`).
   - Loop **`Get Supported Language Labels()`** (`English`, `ไทย (Thai)`, `日本語 (Japanese)`) -> **`Add Option`**.
   - Call **`Set Selected Option`** with **`Subsystem -> Get Preferred Language Label()`**.
   - Bind **`Subsystem -> OnPreferredLanguageChanged`** -> update `ComboBox_Language -> Set Selected Option (LanguageCodeToLabel(NewLanguageCode))`, and in Tab 2 also call **`SelectSpellForEditing`** to reload the chant editor for the new language.
2. **`ComboBox_Language -> On Selection Changed`**:
   - Branch `SelectionType != Direct` (or simply pass through): **`Subsystem -> Set Preferred Language By Label(SelectedItem)`**.
   *(Persists to `GameUserSettings.ini`, automatically updates both Tab 2 and Settings, and applies immediately to Whisper chanting & spellbook saving.)*

---

## 8. Settings Menu (`WBP_Settings`)

`WBP_Settings` should inherit from **`UScrubbySettingsWidgetBase`** (`UUserWidget` C++ base using `BindWidgetOptional`), and optional keybind rows from **`UScrubbyKeyBindRowWidgetBase`**. All dropdown labels use `LOCTEXT` (localization-ready), all settings instant-apply and persist to `GameUserSettings.ini` via **`UScrubbySettingsSubsystem`**, and **zero Blueprint Event Graph wiring is required**.

### One-Time Project Settings Setup (Audio Routing & Key Rebinding)
1. **Audio Buses**: Create a `SoundMix` (`SM_Master`) and `SoundClass` assets (`SC_Master`, `SC_SFX`, `SC_Music`, `SC_Ambience`, `SC_Voice`), then assign them in **Project Settings -> Game -> ScrubbyBoo Settings** (`UScrubbySettingsDeveloperConfig`).
2. **Key Rebinding (Optional)**: In **Project Settings -> Engine -> Enhanced Input -> User Settings**, enable **Enable User Settings**, mark your Input Actions / `IMC_*` mappings as **Player Mappable**, create `WBP_KeyBindRow` inheriting `UScrubbyKeyBindRowWidgetBase`, and assign `KeyBindRowWidgetClass` on `WBP_Settings`.

### Optional Designer Widget Names (`BindWidgetOptional`)
Name your UMG Designer controls to match any subset you want (missing controls are safely ignored):

- **Navigation & Footer**: `Switcher_Tabs` (`WidgetSwitcher`), `Btn_TabDisplay`, `Btn_TabAudio`, `Btn_TabControls`, `Btn_TabVoice`, `Btn_TabAccessibility`, `Btn_ResetDefaults`, `Btn_ResetActiveTab`, `Btn_Close`. *(Set `bRestoreGameInputOnClose = true` when spawning in Pause Menu, `false` in Main Menu.)*
- **Tab 0 — Display**: `Combo_WindowMode`, `Combo_Resolution`, `Check_VSync`, `Combo_FPSLimit`, `Slider_ResScale` (`Txt_ResScale`), `Combo_Quality`, `Btn_AutoDetect`, `Slider_Gamma` (`Txt_Gamma`), `Check_MotionBlur`, `Slider_FOV` (`Txt_FOV`).
- **Tab 1 — Audio**: `Slider_Master` (`Txt_MasterVol`), `Slider_SFX` (`Txt_SFXVol`), `Slider_Music` (`Txt_MusicVol`), `Slider_Ambience` (`Txt_AmbienceVol`), `Slider_VoiceChat` (`Txt_VoiceChatVol`), `Check_MuteUnfocused`.
- **Tab 2 — Controls**: `Slider_MouseSens` (`Txt_MouseSens`), `Check_InvertX`, `Check_InvertY`, `Combo_SprintMode`, `Combo_CrouchMode`, `Slider_CameraBob` (`Txt_CameraBob`), `Check_ShowFPS`, `Box_KeyBindings` (`VerticalBox`/`PanelWidget`), `Btn_ResetKeyBindings`.
- **Tab 3 — Voice**: `Combo_VoiceMode`, `Slider_NoiseGate` (`Txt_NoiseGate`), `Check_SelfMute`, `ProgressBar_MicLevel`, `Combo_MicDevice`, `Combo_ChantLanguage`, `Combo_VoiceModel` (`Auto`, `Low (Fast)`, `Medium (Balanced)`, `High (Best Accuracy)`), `Combo_SkillCastMode` (`Voice (Microphone)`, `Hold to Cast (No Mic)`, `Type to Cast (No Mic)`), `Combo_VoiceTier`, `Check_UseGPU`, `Check_StreamerSafe`.
- **Tab 4 — Accessibility**: `Check_Subtitles`, `Slider_SubScale` (`Txt_SubScale`), `Slider_ShakeScale` (`Txt_ShakeScale`), `Check_ReduceFlashes`, `Combo_Colorblind`, `Slider_ColorblindSeverity` (`Txt_ColorblindSeverity`).
- **`WBP_KeyBindRow` (`UScrubbyKeyBindRowWidgetBase`)**: `Txt_ActionName` (`TextBlock`), `KeySelector` (`InputKeySelector`), `Btn_ResetRow` (`Button`).

### Player Blueprint Hooks (`BP_PlayerFoundation`)
- On `Event BP_OnLocalPlayerReady(LocalController)`: call `Get ScrubbySettingsSubsystem -> ApplyFOVToPlayerController(LocalController)` and bind `OnDisplaySettingsChanged` to re-apply FOV live.
- In Look input handling: pass raw `Axis2D` through `Get ScrubbySettingsSubsystem -> ApplyLookInputSettings(RawLookInput)` before `AddControllerYawInput` / `AddControllerPitchInput`.
- Use `GetControlsSettings().SprintMode` / `CrouchMode`, `CameraBobScale`, and `GetAccessibilitySettings().ScreenShakeScale` / `bReduceFlashes` when driving movement toggles, camera bob, and shakes.
