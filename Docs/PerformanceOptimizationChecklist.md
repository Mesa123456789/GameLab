# ScrubbyBooGame — Blueprint & Content Performance Optimization Checklist

This checklist pairs with our C++ and `Config/DefaultEngine.ini` optimizations so Blueprints, UMG widgets, levels, and art assets maintain **60+ FPS** in multiplayer.

---

## 1. Profiling & Verification (Unreal Insights + Console Stats)

Run these in PIE or a **Development** packaged build via the `~` console:
- `stat unit` — Check **Frame**, **Game** (CPU game thread), **Draw** (CPU render thread), and **GPU** times. Optimize whichever is highest first.
- `stat gpu` — Breakdown of Lumen, Virtual Shadow Maps (VSM), Base Pass, Post Processing, and Lights.
- `stat game` & `stat physics` — Blueprint/C++ ticks and Chaos physics simulation cost.
- `stat ScrubbyBoo` — Custom C++ cycle counters for `GrabSync Tick`, `GrabSync SwingImpacts`, `PlayerPhysics Tick`, `VoiceChat Tick`, and `VoiceRecognizer Tick`.

For hitch & multiplayer frame-time traces:
- Launch with `-trace=cpu,gpu,frame,net` and open the `.utrace` in **Unreal Insights** (`Engine/Binaries/Win64/UnrealInsights.exe`).

---

## 2. Blueprint Tick & UMG Widget Hygiene

- **Disable `Start with Tick Enabled` by default** on all `BP_*` Actors/Components that do not strictly require per-frame logic (doors, cleanables, props, exit zones, UI managers). Use timers (`Set Timer by Event`) or delegates instead.
- **Throttle UI & non-critical BP ticks:** If a Blueprint *must* tick (e.g., distance check or progress indicator), set **Class Defaults → Actor Tick → Tick Interval** to `0.05`–`0.20`s instead of `0.0`.
- **Replace UMG property bindings:** Never bind `Text`, `Percent`, or `Visibility` directly to UMG functions (they evaluate every frame!). Bind once in `Construct` to C++ `BlueprintAssignable` delegates (e.g., `OnCleaningProgressUpdated`, `OnHandStateChanged`, `OnDurabilityChanged`, `OnVADStateChanged`).
- **Never call `GetAllActorsOfClass` or `FindComponentByClass` on Tick** (or inside high-frequency timers). Cache references in `BeginPlay` or use C++ subsystems (`UScrubbyCleaningProgressComponent::FindInWorld`, `UScrubbyGrabRegistrySubsystem`).

---

## 3. Level Lighting & Shadow Budgets (`.umap`)

Software Lumen + Virtual Shadow Maps are enabled for horror atmosphere, so overlapping movable shadow casters are the #1 GPU cost:
- **Minimize overlapping `Movable` shadow-casting lights:** Keep ≤ 2–3 shadow-casting point/spot lights affecting the same room/area.
- **Disable `Cast Shadows` on fill/bounce lights:** Only key lights, flashlights, and dramatic horror spotlights should cast shadows.
- **Set `Max Draw Distance` & `Max Distance Fade Range`** on interior Point/Spot Lights so rooms on the opposite side of the map are culled cleanly.
- **Avoid high-emissive tiny meshes with Lumen** unless intended as light sources; disable **Affect Distance Field Lighting** on small/clutter meshes that don't need GI bounce.

---

## 4. Physics Props, Valuables & Collision

- **Simple Collision over Complex-as-Simple:** Movable/grabbable valuables and props (`BP_*`) must use simple Box/Sphere/Convex hull collision—never `Use Complex Collision As Simple`.
- **Disable `Generate Overlap Events`** on static decorative meshes and non-interactive clutter. Only enable it on triggers, cleanables, and interactive zones.
- **Aggressive Physics Sleep:** On heavy/static-until-grabbed valuables, ensure Chaos sleep family is normal/sensitive (not `Custom` with ultra-low thresholds) so hundreds of resting props do not simulate every frame.
- **Replication hygiene on props:** Ensure resting valuables don't spam replication (`MinNetUpdateFrequency` low when asleep, sensible `NetCullDistanceSquared`).

---

## 5. Mesh LODs, Textures & Shipping Content Audit

- **Static & Skeletal Mesh LODs:** Verify all imported `.fbx` props, rooms, and characters have generated LODs (`LOD0`–`LOD3`) and appropriate screen-size transitions.
- **Texture Max In-Game Size:** Cap non-hero prop textures (roughness/normal/albedo) to `1024` or `512` via **Texture → Compression → Maximum Texture Size** instead of leaving 4K/8K textures uncompressed in memory.
- **Audit unused template assets before shipping:** Large starter/template assets (e.g., `Content/Characters/Mannequins/Textures/Manny/T_Manny_02_BN`, unused `SKM_Quinn_Simple` / `SKM_Manny_Simple` / `Weapons/` meshes) should be excluded or removed from cooked maps/packages if not referenced by actual gameplay.
