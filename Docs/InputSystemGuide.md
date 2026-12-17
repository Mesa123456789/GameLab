# ScrubbyBooGame — Enhanced Input System & Blueprint Migration Guide

> **Goal:** Replace hardcoded key events (e.g., `E`, `G`, `LeftMouseButton`, `Tab`, `V`, `Q`) in `BP_PlayerFoundation` with Unreal Engine 5.6 **Enhanced Input**, wired through `UScrubbyInputConfigDataAsset` and `UScrubbyInputComponent`.
> **Benefit:** Unlocks player-remappable keybinds in `UScrubbySettingsSubsystem`, automatic Settings sensitivity/inversion/Hold-vs-Toggle support, Spirit/UI context switching, and gamepad compatibility without touching C++.

---

## 1. C++ Architecture (`Source/ScrubbyBooGame/Systems/Input/`)

- **`UScrubbyInputConfigDataAsset`** (`ScrubbyInputConfigDataAsset.h`): Holds all `UInputMappingContext` references (`Gameplay`, `Spirit`, `UI`, `AdditionalDefaultContexts`) and `UInputAction` slots. Any unused slot may be left `None` safely.
- **`UScrubbyInputComponent`** (`ScrubbyInputComponent.h`): Client-local `UActorComponent` attached to `BP_PlayerFoundation` (never replicates; only binds on `IsLocallyControlled()` pawns).
  - **Registers** all IMCs from `InputConfig` with `UEnhancedInputUserSettings` so the Key Rebinding tab in `UScrubbySettingsSubsystem` works automatically.
  - **Applies Settings automatically**:
    - `OnLookInput` is already scaled & inverted by `UScrubbySettingsSubsystem::ApplyLookInputSettings` (when `bApplySettingsToLook = true`).
    - `OnSprintChanged` / `OnCrouchChanged` automatically follow `SprintMode` / `CrouchMode` (`Hold` vs `Toggle`).
  - **Auto-routes C++ systems** (when `bAutoRouteToCppSystems = true`):
    - `PushToTalk` → `UScrubbyVoiceChatComponent::SetPushToTalkActive`
    - `ToggleMute` → `UScrubbyVoiceChatSubsystem::ToggleSelfMute`
    - `VoiceCast` → `UVoiceCastingComponent` (branches automatically on `Voice` vs `NoMicHold` vs `NoMicTyped`)
    - `CycleSpell` → `UVoiceCastingComponent::CycleEquippedSpell`
    - `PuppetQTE` → `AScrubbyPlayerBase::SubmitPuppetSkillCheckInput`

---

## 2. Creating the Input Assets in Unreal Editor

Create a clean folder `Content/ScrubbyBoo/Input/` (and `Content/ScrubbyBoo/Input/Actions/`):

### A. Input Actions (`IA_*`)
You can reuse existing actions in `Content/Input/Actions/` (`IA_Move`, `IA_Look`, `IA_Jump`) or create new ones under `Content/ScrubbyBoo/Input/Actions/`:

| Asset Name | Value Type | Notes |
| --- | --- | --- |
| `IA_Move` | `Axis2D (Vector2D)` | Reuses WASD / Left Stick |
| `IA_Look` | `Axis2D (Vector2D)` | Mouse XY / Right Stick |
| `IA_Jump` | `Digital (bool)` | Space |
| `IA_Sprint` | `Digital (bool)` | Left Shift |
| `IA_Crouch` | `Digital (bool)` | Left Ctrl or C |
| `IA_GrabLeft` | `Digital (bool)` | Left Mouse Button |
| `IA_GrabRight` | `Digital (bool)` | Right Mouse Button |
| `IA_UseTool` | `Digital (bool)` | E or F (scrub / use held tool) |
| `IA_DropAll` | `Digital (bool)` | G |
| `IA_Interact` | `Digital (bool)` | E or F (lobby/ritual/door interact) |
| `IA_PushToTalk` | `Digital (bool)` | V |
| `IA_ToggleMute` | `Digital (bool)` | M |
| `IA_VoiceCast` | `Digital (bool)` | Q or R |
| `IA_CycleSpell` | `Axis1D (float)` | Mouse Wheel Axis (1D) |
| `IA_PuppetQTE` | `Digital (bool)` | Space or F (mash to break free) |
| `IA_PauseMenu` | `Digital (bool)` | Escape or P (keep `bConsumeInput` / UI priority) |
| `IA_ToggleTaskList` | `Digital (bool)` | Tab |

### B. Input Mapping Contexts (`IMC_*`)
1. **`IMC_Gameplay`**: Map all gameplay actions above.
2. **`IMC_Spirit`**: Map `IA_Move`, `IA_Look`, `IA_Jump` (ascend), `IA_Crouch` (descend), `IA_PushToTalk`, `IA_ToggleMute`, `IA_PauseMenu`, `IA_ToggleTaskList` (leave out grab/scrub/cast so Soul-Detached players cannot grab props).
3. **`IMC_UI`**: Map `IA_PauseMenu` (so pressing Escape/P closes Pause/Settings menus cleanly).

### C. Enable Key Rebinding (`Player Mappable` Settings)
`Config/DefaultInput.ini` already sets `bEnableUserSettings=True`. For every remappable key inside `IMC_Gameplay`:
1. Expand the key mapping row in `IMC_Gameplay`.
2. Set **Setting Behavior** → **Override Settings** (or **Inherit Settings** on the `UInputAction` itself).
3. Check **Is Player Mappable** (`PlayerMappableKeySettings`):
   - **Name** (`MappingName`): unique identifier, e.g. `GrabLeft`, `GrabRight`, `Interact`, `PushToTalk`, `VoiceCast`.
   - **Display Name**: friendly UI label, e.g. `Left Hand Grab`.
   - **Display Category**: e.g. `Movement`, `Interaction`, `Voice`, `UI`.

> **Quick Automation:** Instead of editing every row manually, enable **Python Editor Script Plugin** (`Edit → Plugins`) and run `Tools/SetupPlayerMappableKeys.py` via **`Tools → Execute Python Script...`** in Unreal Editor. It automatically sets **Override Settings** + `PlayerMappableKeySettings` across `IMC_Gameplay`, `IMC_Spirit`, and `IMC_PauseMenu` (including splitting `IA_Move` into `MoveForward`/`MoveBackward`/`MoveLeft`/`MoveRight`).
>
> Once set, `UScrubbySettingsSubsystem::GetRemappableKeyBindings` and the Settings UI will discover and persist rebinds automatically.

### D. Create `DA_InputConfig`
1. Right-click in `Content/ScrubbyBoo/Input/` → **Miscellaneous → Data Asset** → choose **`ScrubbyInputConfigDataAsset`**.
2. Name it `DA_InputConfig`.
3. Assign `IMC_Gameplay`, `IMC_Spirit`, `IMC_UI` (and `IMC_MouseLook` in `AdditionalDefaultContexts` if used), plus all `IA_*` assets.

---

## 3. Migrating `BP_PlayerFoundation`

1. Open `BP_PlayerFoundation` → **Add Component** → **`ScrubbyInputComponent`** (`ScrubbyInput`).
2. In its Details panel, assign **`InputConfig` = `DA_InputConfig`**.
   - Keep `Auto Initialize On Begin Play = true`, `Auto Route To Cpp Systems = true`, `Apply Settings To Look = true`.
3. Replace hardcoded keyboard/mouse nodes in `BP_PlayerFoundation`'s Event Graph by selecting `ScrubbyInput` in the Components panel and adding **`+` Events**:
   - **Move**: `OnMoveInput (MoveVector)` → `AddMovementInput` (`RightVector * MoveVector.X`, `ForwardVector * MoveVector.Y`).
   - **Look**: `OnLookInput (ScaledLookVector)` → `AddControllerYawInput(X)` and `AddControllerPitchInput(Y)` *(do **not** multiply by sensitivity again — C++ already applied `UScrubbySettingsSubsystem::ApplyLookInputSettings`)*.
   - **Jump**: `OnJumpChanged (bActive)` → `Branch` → `Jump` / `StopJumping`.
   - **Sprint / Crouch**: `OnSprintChanged (bActive)` / `OnCrouchChanged (bActive)` → set walk speed / `Crouch` / `UnCrouch`.
   - **Grab Left / Right**: `OnGrabLeftChanged (bActive)` / `OnGrabRightChanged (bActive)` → trigger left/right physics grab & release on `GrabSyncComponent`.
   - **Use Tool / Scrub**: `OnUseToolChanged (bActive)` → start/stop active cleaning tool scrub.
   - **Drop All / Interact / Pause / Task List**: bind `OnDropAllPressed`, `OnInteractPressed`, `OnPauseMenuPressed`, `OnToggleTaskListPressed`.
   - **Voice Chat / Voice Casting / Puppet QTE**: already auto-routed by C++ (`bAutoRouteToCppSystems = true`). Bind `OnVoiceCastChanged` only if you also want to open/focus the **No-Mic Typed Chant** text box when `GetSkillCastMode() == NoMicTyped`, or update HUD icons.
4. Remove any manual `Add Mapping Context` nodes in `BP_PlayerFoundation` / `BP_PlayerController` that duplicate `DA_InputConfig` so contexts don't double-register.

---

## 4. Context Switching (Spirit Form & Menus)

- **Entering / Exiting Soul-Detached (Spirit) Form**:
  - When `DurabilityComponent->OnSoulDetachedChanged` fires locally (`IsLocalPlayerPawn()`), call:
    - `ScrubbyInput->SetInputContextMode(bSoulDetached ? EScrubbyInputContextMode::Spirit : EScrubbyInputContextMode::Gameplay)`
- **Opening / Closing Pause, Settings, or Shop Menus**:
  - Call `ScrubbyInput->SetUIMappingContextActive(true)` when opening a menu (which also safely releases any held Sprint/Crouch/Grab/PTT states) and `SetUIMappingContextActive(false)` when closing.
  - Or use `SetInputContextMode(EScrubbyInputContextMode::UIOnly)` for full modal UI lock.

---

## 5. Dynamic HUD Key Prompts & Conflict Auto-Swap

- **Never hardcode `[E]` or `[LMB]` in HUD text**:
  - Call `ScrubbyInput->FormatPromptWithKey("Interact", "Press [{Key}] to Interact")` (or `GetKeyDisplayText("GrabLeft", true)` → `"LMB"`).
  - Alternatively, call `UScrubbySettingsSubsystem::GetKeyDisplayText(OwningPlayer, "Interact")` directly inside any UMG widget.
- **Refresh Prompts Live When Keys Change**:
  - In UMG widgets showing key prompts, bind to `UScrubbySettingsSubsystem->OnKeyBindingsChanged` in `Construct` and re-evaluate your prompt text.
- **Automatic Conflict Swapping**:
  - `UScrubbySettingsSubsystem::RemapKeyBinding` automatically swaps any conflicting action's binding back to the previous key so no action is left unbound, and broadcasts `OnKeyBindingsChanged`. Use `FindConflictingKeyBindings` if you want to preview conflicts before confirming.

---

## 6. Player-Driven World Interaction (`EquipmentRack`, `JobBoard`, `Locker`, Doors)

Instead of calling `Enable Input` / `Disable Input` and hardcoding `Keyboard E` on every station:

1. **In `BP_PlayerFoundation`**:
   - **Add Component** → **`ScrubbyInteractionComponent`** (`ScrubbyInteraction`).
   - It automatically sweeps forward from the local camera (`InteractionRange = 260 cm`, `SweepRadius = 12 cm`), hooks into `ScrubbyInput->OnInteractPressed`, and updates prompts live when keys change.
   - Bind **`ScrubbyInteraction → On Focused Interactable Changed (FocusedActor, ActionLabel, FormattedPromptText)`** to show/hide your single HUD prompt widget (`IsValid(FocusedActor)` → visible, text = `FormattedPromptText`).
2. **In `BP_EquipmentRack` (and any interactable prop)**:
   - Remove `BeginOverlap → Enable Input`, `Disable Input`, and `Keyboard E`.
   - Open **Class Settings → Interfaces → Add `ScrubbyInteractableInterface`**.
   - Implement the 3 interface functions:
     - **`CanInteract`**: **Return `true`** *(important: Blueprint interface bool functions default to `false` if not overridden!)*.
     - **`GetInteractLabel`**: Return `"Open Equipment Rack"` (or `"Select Job"`, etc.).
     - **`OnInteract`**: Open your station UI widget (and call `ScrubbyInput->SetUIMappingContextActive(true)`).
   - Ensure the prop's mesh or interaction collider blocks the `Visibility` channel (or match `ScrubbyInteraction->TraceChannel`).
