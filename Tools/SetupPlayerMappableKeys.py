"""
ScrubbyBooGame — Unreal Editor Python Utility
Populates PlayerMappableKeySettings (Override Settings) on IMC_Gameplay,
IMC_Spirit, and IMC_PauseMenu so UEnhancedInputUserSettings and the Settings
Key Rebinding UI automatically discover every remappable action.

Run inside Unreal Editor:
  Tools -> Execute Python Script... -> select Tools/SetupPlayerMappableKeys.py
"""

import re
import unreal

TARGET_IMC_PATHS = [
    "/Game/ScrubbyBoo/Input/IMC_Gameplay",
    "/Game/ScrubbyBoo/Input/IMC_Spirit",
    "/Game/ScrubbyBoo/Input/IMC_PauseMenu",
]

# Action Asset Name -> (MappingName, DisplayName, DisplayCategory)
ACTION_CONFIG = {
    "IA_Jump": ("Jump", "Jump", "Movement"),
    "IA_Sprint": ("Sprint", "Sprint", "Movement"),
    "IA_Crouch": ("Crouch", "Crouch", "Movement"),
    "IA_GrabLeft": ("GrabLeft", "Left Hand Grab", "Interaction"),
    "IA_GrabRight": ("GrabRight", "Right Hand Grab", "Interaction"),
    "IA_UseTool": ("UseTool", "Use / Scrub Tool", "Interaction"),
    "IA_DropAll": ("DropAll", "Drop All Items", "Interaction"),
    "IA_Interact": ("Interact", "Interact", "Interaction"),
    "IA_PuppetQTE": ("PuppetQTE", "Struggle / QTE", "Interaction"),
    "IA_PushToTalk": ("PushToTalk", "Push to Talk", "Voice"),
    "IA_ToggleMute": ("ToggleMute", "Toggle Mute", "Voice"),
    "IA_VoiceCast": ("VoiceCast", "Voice Cast / Skill", "Voice"),
    "IA_CycleSpell": ("CycleSpell", "Cycle Skill", "Voice"),
    "IA_PauseMenu": ("PauseMenu", "Pause / Settings", "UI"),
    "IA_ToggleTaskList": ("ToggleTaskList", "Task Checklist", "UI"),
}

# Direction overrides for 2D IA_Move keyboard keys
MOVE_KEY_DIRECTIONS = {
    "W": ("MoveForward", "Move Forward", "Movement"),
    "Up": ("MoveForward", "Move Forward", "Movement"),
    "S": ("MoveBackward", "Move Backward", "Movement"),
    "Down": ("MoveBackward", "Move Backward", "Movement"),
    "A": ("MoveLeft", "Move Left", "Movement"),
    "Left": ("MoveLeft", "Move Left", "Movement"),
    "D": ("MoveRight", "Move Right", "Movement"),
    "Right": ("MoveRight", "Move Right", "Movement"),
}

# Continuous analog axis keys that should not appear as discrete keybind rows
IGNORED_AXIS_KEYS = {
    "Mouse2D",
    "MouseX",
    "MouseY",
    "MouseWheelAxis",
    "Gamepad_Left2D",
    "Gamepad_LeftX",
    "Gamepad_LeftY",
    "Gamepad_Right2D",
    "Gamepad_RightX",
    "Gamepad_RightY",
}


def _extract_key_name(key_struct):
    """Safely extracts the UE FKey name string from an unreal.Key struct."""
    if key_struct is None:
        return ""

    try:
        key_name = key_struct.get_editor_property("key_name")
        if key_name:
            return str(key_name)
    except Exception:
        pass

    try:
        exported = key_struct.export_text()
        match = re.search(r'KeyName="([^"]+)"', exported)
        if match:
            return match.group(1)
        if exported:
            return exported.strip()
    except Exception:
        pass

    return str(key_struct)


def _split_pascal_case(text):
    return re.sub(r"(?<!^)(?=[A-Z])", " ", text).strip()


def _resolve_mapping_config(action_name, key_name):
    """
    Returns (mapping_name, display_name, display_category) for remappable entries,
    or None if the mapping should be set to IGNORE_SETTINGS.
    """
    if action_name == "IA_Look" or key_name in IGNORED_AXIS_KEYS:
        return None

    if action_name == "IA_Move":
        return MOVE_KEY_DIRECTIONS.get(key_name, None)

    if action_name in ACTION_CONFIG:
        return ACTION_CONFIG[action_name]

    # Fallback for any custom IA_* added later
    clean_name = action_name[3:] if action_name.startswith("IA_") else action_name
    if not clean_name:
        return None
    return (clean_name, _split_pascal_case(clean_name), "General")


def _configure_imc(asset_path):
    imc = unreal.EditorAssetLibrary.load_asset(asset_path)
    if imc is None:
        unreal.log_warning(f"[SetupPlayerMappableKeys] Skipping missing asset: {asset_path}")
        return (0, 0)

    mappings = list(imc.get_editor_property("mappings"))
    updated_mappings = []
    override_count = 0
    ignored_count = 0

    for mapping in mappings:
        action = mapping.get_editor_property("action")
        key_struct = mapping.get_editor_property("key")
        key_name = _extract_key_name(key_struct)

        if action is None:
            updated_mappings.append(mapping)
            continue

        action_name = action.get_name()
        resolved = _resolve_mapping_config(action_name, key_name)

        if resolved is None:
            mapping.set_editor_property(
                "setting_behavior",
                unreal.PlayerMappableKeySettingBehaviors.IGNORE_SETTINGS,
            )
            mapping.set_editor_property("player_mappable_key_settings", None)
            ignored_count += 1
            unreal.log(f"  [Ignore]   {asset_path} | {action_name} ({key_name})")
        else:
            mapping_name, display_name, display_category = resolved
            settings_obj = unreal.new_object(unreal.PlayerMappableKeySettings, outer=imc)
            settings_obj.set_editor_property("name", unreal.Name(mapping_name))
            settings_obj.set_editor_property("display_name", unreal.Text(display_name))
            settings_obj.set_editor_property("display_category", unreal.Text(display_category))

            mapping.set_editor_property(
                "setting_behavior",
                unreal.PlayerMappableKeySettingBehaviors.OVERRIDE_SETTINGS,
            )
            mapping.set_editor_property("player_mappable_key_settings", settings_obj)
            override_count += 1
            unreal.log(
                f"  [Override] {asset_path} | {action_name} ({key_name}) -> "
                f"Name={mapping_name}, Display='{display_name}', Category='{display_category}'"
            )

        updated_mappings.append(mapping)

    imc.modify()
    imc.set_editor_property("mappings", updated_mappings)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(imc, only_if_is_dirty=False)
    if not saved:
        unreal.log_warning(f"[SetupPlayerMappableKeys] Failed to save {asset_path}")

    return (override_count, ignored_count)


def run():
    total_override = 0
    total_ignored = 0

    unreal.log("[SetupPlayerMappableKeys] Configuring Input Mapping Contexts...")
    for path in TARGET_IMC_PATHS:
        ov, ig = _configure_imc(path)
        total_override += ov
        total_ignored += ig

    unreal.log(
        f"[SetupPlayerMappableKeys] Done! {total_override} mappings set to Override Settings, "
        f"{total_ignored} axis/look mappings set to Ignore Settings."
    )


if __name__ == "__main__":
    run()
