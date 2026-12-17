# Backlog · Player, Physics และ Cleaning

สถานะเริ่มต้นของทุก task คือ **รอเมษาอนุมัติ** ตรวจ branch และ Git status ก่อนเริ่ม กำหนด base commit และไฟล์จริงตาม task

- P-01 ถึง P-06 ใช้ `PlayerSystem` เดิมและทำด้วย Blueprint เท่านั้น Cleaning พัฒนาแยกบน `CleaningSystem` เมื่อเมษาหรือทีมจัดเตรียม ห้าม AI สร้าง branch หรือ worktree
- PC-01 และ QA-01 ระบุ asset revision ที่ใช้ร่วมกัน ให้แต่ละระบบใช้ fixture ของตนเพื่อทดสอบระหว่างที่อีกระบบยังไม่พร้อม เมื่อใช้ working directory เดียวกันให้ผลัดกันทำงาน
- ตรวจโฟลเดอร์ คลาส โมดูล interface และ naming ที่มีอยู่ก่อนระบุไฟล์ใหม่ หากต้องใช้โฟลเดอร์ใหม่ ให้เสนอ path, จุดประสงค์, เหตุผลที่ใช้ของเดิมไม่ได้ และรายการไฟล์ที่คาดไว้ แล้วรอเมษาอนุมัติ

- งานพัฒนาใช้ [Implementation Only](../../AGENTS.md#workflow--implementation-only) เมษาเป็นผู้ทดสอบ gameplay ตามเกณฑ์ที่อนุมัติ รายการใน backlog ระบุเกณฑ์ของแต่ละ task

## Input และอุปกรณ์ · ปรับรอบสุดท้าย · 17 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `PlayerSystem` ฐาน `8bbc71c` · Blueprint และ Enhanced Input เท่านั้น ไม่แตะ C++ หรือ networking

- V = Push to Talk: IMC_Gameplay และ IMC_Spirit ผูก V กับ IA_PushToTalk (mapping `PushToTalk`, "Push to Talk (hold)", Voice) C++ ScrubbyInput ส่ง Started/Completed/Canceled ไปที่ `SetPushToTalkActive` อยู่แล้ว BP_PlayerFoundation `On Push To Talk Changed` ตั้ง voice mode เป็น PushToTalk และยกเลิก self-mute เมื่อกด WBP_MatchHUD `RefreshMic` แสดงไมค์จางเมื่อโหมด PTT และไม่ได้กด และ bind `OnPushToTalkChanged`
- Q: `On Drop All Pressed` บันทึกเวลา, IA_DropAll Completed แตะสั้นกว่า `ThrowHoldThreshold` (0.3) = ปล่อย, ค้าง = ขว้างตามกล้อง แรงจาก `MinThrowStrength` (500) ถึง `MaxThrowStrength` (1400 cm/s VelChange) ภายใน `ThrowChargeDuration` (1.0) ฟังก์ชันใหม่ `ApplyThrowImpulse` ข้ามถังขยะ Canceled ล้างสถานะอย่างเดียว
- จับมือเดียว: TryOverlapGrab เพิ่ม Branch `bAllowTwoHandSameObject` (false) กันมือที่สองเข้าร่วมวัตถุเดิม GrabSync `bAllowSamePlayerTwoHandGrab` เป็น false อยู่แล้ว
- ซูม: `ZoomMultiplier` 1.7
- ไม้ถูพื้น: BP_Mop `UpdateHeldItemView` เพิ่ม MathExpression ยกมุมตามกล้อง (`MopLookUpStartPitch` -10, `MopLookUpFollow` 1, `MopLookUpMaxTilt` 115) ไม่แตะ BP_CobwebBroom
- ข้อจำกัด: แรงขว้างทำงานเฉพาะฝั่งที่มี authority (single player / host) client ต้องมี server throw RPC จากโชต

## Input Mapping · ปุ่มควบคุมชุดใหม่ · 17 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `PlayerSystem` ฐาน merge `5abd6d0` (origin/main 96aa369 + 3500888) · Blueprint และ Enhanced Input เท่านั้น ไม่แตะ C++

- `IMC_Gameplay`: F→`IA_GrabRight` (mapping `GrabObject`), Q→`IA_DropAll` (`DropHeldObject`), LMB→`IA_UseTool` (`UseToolHold`), V→`IA_ToggleMute` (`ToggleMicrophone`), RMB→`IA_Zoom` ใหม่ (`CameraZoom`), R→`IA_VoiceCast` (ชื่อแสดง Activate Skill) · ลบ LMB→`IA_GrabLeft`, V→`IA_PushToTalk`, G, M
- `IMC_Spirit`: V→`IA_ToggleMute` (`ToggleMicrophone`), ลบ V→`IA_PushToTalk`
- ตั้งชื่อ mapping ใหม่ให้ปุ่มที่เปลี่ยน เพื่อไม่ให้ค่าที่ผู้เล่นบันทึกไว้แบบเก่า (เช่น UseTool=F) กลับมาทับ · `Interact` และ `VoiceCast` ใช้ชื่อเดิม
- `BP_PlayerFoundation`: `On Grab Right Changed` กด F → มือขวาก่อน ถ้ามือขวาถือแล้วใช้มือซ้าย (`bGrabReachLeft`) ปล่อย F → รอ `GrabReachGraceTime` (0.4 วิ) ถ้ามือยังว่างจึงหดมือ · `On Drop All Pressed` ใหม่ ปล่อยทั้งสองมือ · `IA_Zoom` + `ZoomStep` (timer 0.016 วิ เฉพาะตอนซูม) ปรับ FOV ให้ภาพใหญ่ขึ้น `ZoomMultiplier` (1.5) ด้วย `ZoomInterpSpeed` (12) · คีย์ debug V → F8 (node เดิมไม่ได้ต่อ logic)
- ข้อจำกัด: ปุ่ม Push to Talk ไม่มีปุ่ม (ค่าเริ่มต้นเป็น Open Mic) · R ใน `BP_LobbyPlayerController` ยังเป็น Ready ในล็อบบี้ · eye spring/mouth morph ของ MainCha2 ใส่กับ `MainCha__2_` ไม่ได้เพราะไม่มีกระดูกตาและ morph ปาก (สำรอง BP เดิมไว้ที่ `C:\Users\masap\GameLab-Backups\PlayerSystem-3500888`)

## MainCha2 · คืน Physical Animation แบบ floppy เดิม · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · ผู้เล่นเดียว · Claude Code รับช่วงจาก Codex · `PlayerSystem` ฐาน `f2eaf8c` (มีงาน Codex ที่ยังไม่ commit) · Unreal MCP พอร์ต 3000

- **สาเหตุการเสียรูป:** `MainCha2_Skeleton` ถูกสร้างใหม่ตอน import และทุก bone มี Translation Retargeting = Animation เมื่อเล่นแอนิเมชันของ Manny ผ่าน compatible skeleton กระดูกจึงรับความยาวกระดูกของ Manny (pelvis 57 → 93.8 cm, head 96.8 → 155.2 cm) Codex แก้ปลายเหตุด้วยการถอด `ABP_Unarmed` ใช้ `ABP_PlayerGrabIK` เป็น Anim Class หลัก และ blend กับ Local Space Ref Pose ขาจึงค้างตาม reference pose และ physical animation ขับลำตัวไปหา A-pose ด้วย `PhysicsBlendWeight` 1.0 กับแรง drive ต่ำ ตัวจึงงอผิดธรรมชาติ
- **ค่าที่กู้จากประวัติ:** ตั้ง retargeting แบบเดียวกับ `MainCha_Skeleton` (root = Animation, pelvis = AnimationScaled, ที่เหลือ = Skeleton) · `CharacterMesh0` กลับมาใช้ `ABP_Unarmed` และ BeginPlay ตั้ง `ABP_PlayerGrabIK` เป็น Post Process อีกครั้ง · ค่า Physical Animation กลับเป็นค่าตั้งแต่ 30c4a0a: `PhysicalAnimationStrength` 0.75 (เดิม 0.3), `PhysicsBlendWeight` 0.55 (1.0), `PositionStrength` 500 (100), `OrientationStrength` 650 (120), `Damping` 65 (10) · head drive กลับไปใช้ `HeadBackwardTilt` ตามแกนข้างของ `neck_01` แทน target ศูนย์
- **`ABP_PlayerGrabIK`:** Input Pose ต่อเข้า Local To Component ตรงเหมือนเดิม ลบ Local Space Ref Pose / Blend Bone By Channel, โหนดแกว่งขา thigh/calf และฟังก์ชัน `UpdateMainChaWalk` · การเอื้อมแขนใช้ `upperarm_l/r` แบบ Replace ใน Parent Bone Space = reference pose ของ upperarm หมุนรอบแกน local Y (`LeftUpperArmY`/`RightUpperArmY` 14.75°) และ Z (`LeftUpperArmZ`/`RightUpperArmZ` 74.25°) Roll 0 จึงไม่รับ twist จากแอนิเมชัน (`UpdateArmReachRotation` ใน Update เดิม)
- คงไว้: `MainCha2`, uniform scale 1.098915 (สูงเท่า MainCha1 165.8 cm), ตาสปริง, ปาก, Physics Asset, การจับ, จุดถืออิงกล้อง, ย่อ, crosshair, ไม้ถู, ถังขยะ และ HUD · ไม่ได้แก้ rig, FBX หรือ Cleaning
- Compile Blueprint 20 รายการใต้ `/Game/ScrubbyBoo` ผ่าน 0 failed · lint `BP_PlayerFoundation` และ `ABP_PlayerGrabIK` ไม่พบปัญหา · ไม่รัน PIE

### Checklist ทดสอบด้วยตนเอง

1. `Lvl_Test_Cleaning` Standalone PIE กด V: ยืนด้วยท่า idle ของ Manny สัดส่วนไม่ยืด เดินแล้วเข่างอเป็นจังหวะ หยุดแล้วลำตัวโยกตามแรงเฉื่อย แขนและหัวห้อยแบบ floppy
2. เอื้อมแขนซ้าย/ขวา: แขนยื่นไปข้างหน้าและออกด้านข้างเล็กน้อย ไม่บิด จับ ลาก ถู ย่อ และ HUD ทำงานเหมือนเดิม
3. ตาสปริงและปากยังทำงาน

### ข้อจำกัดที่ทราบ

- ค่า Physical Animation ห้าค่าข้างต้นถูกเปลี่ยนเป็น 0.3/1.0/100/120/10 โดยไม่มีบันทึก จึงคืนเป็นค่าที่บันทึกไว้ หากค่าใหม่เป็นค่าที่เมษาตั้งเอง ให้แก้กลับใน Class Defaults
- มุมเอื้อมเป็นค่าที่ Codex ตั้งไว้ อาจต้องปรับหลังทดสอบ · ตัวแปรท่าเดินของ Codex (`LeftThighStride` ฯลฯ) ยังอยู่แต่ไม่ถูกใช้

## PlayerSystem · เปลี่ยนตัวละคร MainCha รุ่น rig ใหม่ ตาสปริง และปากพร้อมใช้ · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · ผู้เล่นเดียว · Claude Code · `PlayerSystem` ฐาน `f2eaf8c` · UE 5.6.1 · Unreal MCP พอร์ต 3000 (`C:\Users\masap\GameLab`)

- **ไฟล์ต้นทาง:** `C:\Users\masap\Downloads\MainCha_UE-20261201T081912-89be.fbx` (MD5 `1ff26ca9…` ตรงกับ `Downloads\MainCha_UE\MainCha_UE.fbx` รอบที่ 2 หลังแก้ปากและคอ) คัดลอกไปที่ `Saved/Imports/MainCha2/MainCha2.fbx` (ไม่อยู่ใน Git) แล้ว import ด้วย FBX importer เดิม: Skeletal Mesh, Morph Targets เปิด, Animation ปิด, Import Normals, materials และ textures เปิด, scale 1
- **asset ใหม่ใน `/Game/ScrubbyBoo/Art/Characters/MainCha/`:** `MainCha2` (109 กระดูก), `MainCha2_Skeleton`, `MainCha2_PhysicsAsset`, วัสดุ `Body_004`, `Eye_004`, `bLACE_003`, `Deepgrey_004`, `White_004` และ texture `Cha_Body`, `Cha_Eye` ความสูง mesh 150.9 cm ใกล้รุ่นเดิม (150.7) และหันไปทาง +Y เหมือนเดิม จึงใช้ transform เดิมของ `CharacterMesh0` (Z -86, Yaw -90, scale 1.1) และไม่แตะ capsule หรือกล้อง
- **Skeleton ใหม่:** skeleton เดิมไม่เข้ากัน (รุ่นใหม่ไม่มี `neck_02`, `head` ต่อจาก `neck_01` และเพิ่มกระดูกหน้า หู และตา) จึงสร้าง `MainCha2_Skeleton` และตั้ง `SK_Mannequin` เป็น compatible skeleton เหมือนรุ่นเดิม เพื่อให้ `ABP_Unarmed` ยังใช้ได้ ชื่อกระดูกแขน ขา และลำตัวตาม UE5 Mannequin แกนกระดูกแบบ Mannequin แต่ ref pose เป็น A-pose
- **Physics Asset:** สร้างจาก mesh ใหม่แบบ Capsule, minBoneSize 20 แล้วลบ body ของลูกตาออก เหลือ 12 body: `pelvis`, `spine_03`, `spine_05`, `head`, `upperarm_l/r`, `hand_l/r`, `thigh_l/r`, `foot_l/r` และ 11 constraint (`head` ต่อกับ `spine_05`) ฟิสิกส์ยังเริ่มใต้ `spine_01` ตามกราฟเดิม ขายัง kinematic
- **`ABP_PlayerGrabIK`:** เปลี่ยน Target Skeleton เป็น `MainCha2_Skeleton` (เดิม `SK_Mannequin`) Two Bone IK ของมือ/เท้าและ pelvis ใช้ชื่อกระดูกเดิมได้ เพิ่ม `UpdateEyePhysics` ใน `EventBlueprintUpdateAnimation` (ต่อจาก Sequence เดิมเป็น `then_2` ไม่เพิ่ม Event Tick) และโหนด Transform (Modify) Bone สองตัวต่อท้าย IK มือ: `eye_l1`, `eye_r2` แบบ Rotation Additive ใน Parent Bone Space ไม่แก้ translation หรือ scale
- **`BP_PlayerFoundation`:** `CharacterMesh0` ใช้ `MainCha2` (Physics Asset มากับ mesh) เปลี่ยน `Get Socket Transform` ใน `ConfigureUpperBodyJointLimits` จาก `neck_02` เป็น `neck_01` เพราะกระดูกที่ไม่มีอยู่จะคืน transform ของ component เพิ่มตัวแปรและฟังก์ชันปาก แล้วเรียก `ApplyMouthMorphTargets` ท้าย BeginPlay

### ตาสปริง

`UpdateEyePhysics` อ่านทิศหน้าจริงของกระดูก `head` หลังฟิสิกส์ของเฟรมก่อน (แกน Y ของ head คือด้านหน้า แกน X คือด้านบน) และความเร็วของ Pawn แล้วคำนวณสปริงแยกตาซ้าย/ขวา แกน yaw และ pitch ผ่าน `StepEyeAxis` เมื่อหัวหมุน ตาจะหมุนสวนทางตาม inertia แล้วสปริงดึงกลับ ความเร่งด้านข้าง ขึ้นลง และหน้าหลังผลักตาเล็กน้อย ตาขวาใช้สปริงอ่อนกว่าและ inertia มากกว่าตาม `EyeAsymmetry` เพื่อให้สองตาขยับไม่พร้อมกัน มุมถูก clamp ด้วย `EyeRotationLimit` และ dt สูงสุด 0.05 วินาทีกันกระตุก ตาหมุนรอบจุดกลางของกระดูกตาเท่านั้นและไม่เลื่อนออกจากเบ้า ปิดได้ด้วย `EyePhysicsEnabled`

| ค่าใน `ABP_PlayerGrabIK` (Class Defaults) | หมวด | ค่าเริ่มต้น |
| --- | --- | --- |
| `EyePhysicsEnabled` | `ScrubbyBoo\|EyePhysics` | `true` |
| `EyeInertiaStrength` | `ScrubbyBoo\|EyePhysics` | `1.0` (องศาที่ตาสวนต่อองศาที่หัวหมุน) |
| `EyeRotationLimit` | `ScrubbyBoo\|EyePhysics` | `22` องศา |
| `EyeSpringStrength` | `ScrubbyBoo\|EyePhysics` | `90` |
| `EyeDamping` | `ScrubbyBoo\|EyePhysics` | `9` |
| `EyeReturnSpeed` | `ScrubbyBoo\|EyePhysics` | `2.5` |
| `EyeAccelerationStrength` | `ScrubbyBoo\|EyePhysics` | `0.25` |
| `EyeAsymmetry` | `ScrubbyBoo\|EyePhysics` | `0.18` |

### ปาก

Morph Targets ที่ import มา: `Mouth_Open`, `Mouth_Wide`, `Mouth_O`, `Mouth_Smile`, `Mouth_Frown` ปากใช้ morph target เท่านั้น ไม่ขับกระดูก `c_jawbone_x` หรือ `c_lips_*` จึงไม่ซ้อนกับ deformation ของกระดูก และ morph ทำงานก่อน skinning ปากจึงติดหน้าเมื่อหัวขยับ

| ใน `BP_PlayerFoundation` | หมวด | หน้าที่ |
| --- | --- | --- |
| `MouthOpenAmount`, `MouthWideAmount`, `MouthOAmount`, `MouthSmileAmount`, `MouthFrownAmount` | `ScrubbyBoo\|Mouth` | ค่า 0.0–1.0 เริ่มที่ 0 |
| `SetMouthOpenness(Amount)` | `ScrubbyBoo\|Mouth` | clamp 0–1 แล้วตั้ง `Mouth_Open` เป็นจุดต่อ amplitude เสียงในอนาคต |
| `SetMouthShape(Open, Wide, O, Smile, Frown)` | `ScrubbyBoo\|Mouth` | ตั้งทั้งห้าค่าแล้วเรียก `ApplyMouthMorphTargets` |
| `ApplyMouthMorphTargets()` | `ScrubbyBoo\|Mouth` | ส่งค่าทั้งห้าเข้า `Set Morph Target` |

ไม่ได้ทำ microphone, voice detection, voice networking หรือ lip-sync และไม่ได้แตะระบบ Voice Interaction

### Checklist ทดสอบด้วยตนเอง

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` ใน Standalone PIE ผู้เล่นเดียว ในมุม FPS ไม่ควรเห็นตัวละคร ของที่ถือและอุปกรณ์ Cleaning ยังเห็น
2. กด V ควรเห็น MainCha รุ่นใหม่ครบ พร้อมตา ปาก หู วัสดุและ texture ถูกต้อง เท้าแตะพื้น ไม่จม ไม่ลอย crosshair หายไป
3. เดิน หยุด หมุนเมาส์เร็ว ๆ และกระโดด ตาสองข้างควรหน่วงและเด้งกลับแยกกัน ไม่หมุนเกินขอบ ไม่กระตุก ไม่หลุดเบ้า
4. ตรวจความย้วย: หัวต้องติดคอ คอไม่ยืด แขนแกว่งเป็นธรรมชาติ ขามั่นคง ตัวไม่สั่นจากการชนกันเอง
5. จับด้วยมือซ้าย ขวา สองมือ ปล่อยทีละข้าง ไม้ถู F ถู ลากถังขยะ เก็บขยะ คราบ หยากไย่ HUD และ Left Ctrl ย่อ ต้องทำงานเหมือนเดิม
6. ทดสอบปาก: ตั้ง `MouthOpenAmount` เป็น 1 ใน Class Defaults ของ `BP_PlayerFoundation` ชั่วคราว แล้วกด V ปากควรเปิดและติดหน้า

### ข้อจำกัดที่ทราบ

- Unreal เปลี่ยนชื่อกระดูกตาเป็น `eye_l1` และ `eye_r2` เพราะชื่อ `eye_l`/`eye_r` ซ้ำกับ object mesh `Eye_L`/`Eye_R` ใน FBX (เทียบชื่อแบบไม่สนตัวพิมพ์) หากต้องการชื่อเดิม ให้เปลี่ยนชื่อ mesh object ใน Blender แล้ว export ใหม่ จากนั้นแก้ชื่อในโหนดตาสองตัว
- Physics Asset ใหม่ไม่มี body ที่ `spine_01` และใช้ `thigh` แทน `calf` ต่างจากรุ่นเดิม การตั้งค่าในกราฟที่เรียก `spine_01` และ `neck_02` (drive และ limit) จึงไม่มีผลกับรุ่นใหม่ ส่วนที่มีผลคือ `spine_03`, `spine_05`, แขน และ `head` ยังไม่ได้ปิด collision ระหว่าง body ในตัวเองเพิ่มเติม (เหมือนรุ่นเดิม)
- รุ่นใหม่เป็น A-pose ท่าจาก `ABP_Unarmed` ใช้ rotation ของ Manny ตามชื่อกระดูก ไหล่และศอกอาจต่างจากรุ่นเดิมเล็กน้อย ค่า Joint Target ของ IK ยังเป็นค่าเดิม
- วัสดุและ texture ใหม่อยู่ที่ราก `MainCha/` เพราะชื่อ `Cha_Body`/`Cha_Eye` ซ้ำกับของเดิมใน `Texture/` ยังไม่ย้ายโฟลเดอร์
- ค่า eye spring เป็นค่าตั้งต้น ยังไม่ได้รัน PIE ตาม Implementation Only
- asset รุ่นเดิม `MainCha1`, `MainCha_Skeleton`, `MainCha_PhysicsAsset`, `Material/Body`, `Material/Eye` และ `Texture/*` ยังอยู่ครบและไม่มี asset อื่นอ้างแล้ว หากต้องการย้อนกลับ ให้ตั้ง `CharacterMesh0` เป็น `MainCha1` และ Target Skeleton ของ `ABP_PlayerGrabIK` กลับเป็น `SK_Mannequin` จะลบ asset รุ่นเดิมหลังเมษาอนุมัติเท่านั้น
## Customize · ตัวละครใหม่และหน้า Customize · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `Customize`

- ตัวละคร: `/Game/ScrubbyBoo/Art/Characters/MainCha2/MainCha__2_` (ที่เมษาตั้งใน `BP_PlayerFoundation`) ใช้ทั้งในเกมและในพรีวิว `BP_CustomizePreview` (component `Character`, ไม่มี collision)
- slot วัสดุจริง → หมวด: `Body`→Body, `Hat`→Hat, `Shirt`→Shirt, `Collar`→Collar, `Apron`→Apron, `Pan`→Pants, `Shoes`→Shoes (ไม่แตะ `Eye`, `Mouth`) จับคู่ด้วยชื่อ slot ใน `BFL_Customize.GetPartSlotName` ไม่ใช้เลข index
- วัสดุทั้ง 7 ใน `MainCha2/` มี Vector Parameter `Color` (กลุ่ม Customize): เสื้อผ้าแทนค่าคงที่สีเดิมด้วย parameter ค่าเริ่มต้นเท่าเดิม ส่วน `Body` คูณ texture ผิวเดิมด้วย `Color` (ค่าเริ่มต้นขาว = หน้าตาเดิม) จึงคงลายและแสงเงาเดิม
- `BFL_Customize.ApplyPartColor` ใช้ Create Dynamic Material Instance ต่อ slot ซึ่งคืน MID เดิมถ้ามีแล้ว จึงสร้างครั้งเดียวต่อ mesh และเปลี่ยนเฉพาะ slot นั้น
- `WBP_Locker`: แยก `PendingColors` (สีที่กำลังเลือกทุกหมวด) กับ `CommittedColors` (ที่ยืนยันแล้ว) เปลี่ยนหมวดไม่รีเซ็ตสีอีก SELECT ยืนยันสีหมวดนั้น SAVE บันทึกทุกหมวดที่เห็นลง `BP_CustomizeSave` slot `ScrubbyBoo_Customize` แล้วใส่สีให้ตัวละครที่เล่นทันที
- แท็บ: BODY (ใหม่) + HAT/SHIRT/APRON/PANTS/SHOES ใช้ไอคอน `Art/UI/MainMenu/Custom/T_UI_Customize_*` ขนาดจริงไม่ยืด ไอคอนเป็นสีกรมท่าตอน hover หรือเลือก ส่วน COLLAR ยังเป็นข้อความเพราะไม่มีไอคอน Collar การ์ดชิ้นงานใช้ภาพชิ้นเสื้อผ้าเดิมใน `Blueprints/Custom/` ส่วน Body ใช้ไอคอน Body การ์ดคงสัดส่วนด้วย ScaleBox
- ตัวละครที่เล่น: `AC_CustomizeAppearance` เพิ่มเป็น component ใน `BP_PlayerFoundation` (ไม่แก้ graph) ตอน BeginPlay และเมื่อเปลี่ยน controller จะโหลด save แล้วใส่สี เฉพาะ pawn ที่ผู้เล่นเครื่องนี้ควบคุม ไม่มี replication
- `WBP_Settings`: CLOSE ซ้ายล่าง RESET DEFAULT ขวาล่าง บรรทัดเดียวกัน ไม่แก้ logic
- สำรองไฟล์ก่อนแก้ที่ `C:\Users\masap\GameLab-Backups\2026-12-15-Customize\`

### Checklist ทดสอบด้วยตนเอง

1. เปิด Settings: CLOSE มุมซ้ายล่าง RESET DEFAULT มุมขวาล่าง ลองย่อหน้าต่างแล้วปุ่มยังอยู่มุม
2. เปิด `Lvl_Lobby` กดใช้ Locker ต้องเห็นตัวละคร MainCha__2_ ทางซ้าย แท็บ BODY ถูกเลือก
3. เปลี่ยนสีเสื้อ แล้วไปกางเกง เปลี่ยนสี แล้วกลับเสื้อ สีเสื้อต้องยังอยู่ทั้งในพรีวิวและวงล้อ
4. แท็บ BODY: สีผิวเปลี่ยน ตา ปาก เสื้อผ้าไม่เปลี่ยน ลายผิวเดิมยังเห็น
5. hover แท็บ ไอคอนต้องเห็นชัดบนพื้นครีม แท็บที่เลือกค้างสีเหลือง
6. กด SAVE ปิด Locker ตัวละครที่เล่นต้องเปลี่ยนสีตาม เปิด Locker ใหม่สีต้องกลับมา
7. เข้าด่านเล่น ตัวละครต้องใช้สีที่ Save และ ragdoll/animation ปกติ

## UI · หน้า Play / Host & Join ตามแบบอ้างอิง · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `UI`

- จัดหน้า Play ใหม่ตาม `UI_Ref_JoinRoom`: ลูกศร Back มุมซ้ายบน, PLAY, คอลัมน์ Host 35% และ Find Room 65%, ไอคอน Settings มุมขวาบน, เบลอพื้นหลัง (`Deco_Blur`)
- Public/Private (`Btn_PrivacyPublic`, `Btn_PrivacyPrivate`) ส่งค่า `bIsPrivate` ที่ C++ รองรับอยู่แล้วให้ `CreateSession` ปุ่ม CREATE คือ `Btn_Host` เดิม และใช้ชื่อห้องจาก `EditableTextBox_Roomname` (ว่างใช้ `Scrubby Test` ตามเดิม)
- รายการห้องสร้าง `WBP_RoomRow` ต่อผลลัพธ์จาก `OnSessionsFound` แสดงชื่อห้อง ผู้เล่น/สูงสุด และ JOIN ที่เรียก `JoinSessionByIndex` ห้องเต็มแสดงตัวเลขสีเหลืองและปุ่ม FULL ที่กดไม่ได้ ไม่มีห้องแสดงข้อความว่าง
- `Btn_Find` เป็นไอคอนรีเฟรชวาดด้วย UMG, `Btn_Join` ใหญ่เดิมถูกซ่อนแต่ยังอยู่, Direct IP ใช้งานเหมือนเดิม
- ไม่มีระบบชื่อผู้เล่นและ Room ID จึงไม่ได้เพิ่มช่อง NAME และคงช่อง Direct IP

### Checklist ทดสอบด้วยตนเอง

1. กด Play แล้วกดลูกศร Back ต้องกลับเมนู กดไอคอนเฟืองต้องเปิด Settings
2. เลือก Private แล้วปล่อยเมาส์ ปุ่มต้องค้างสีเหลือง ตั้งชื่อห้องแล้วกด CREATE ต้องเข้า Lobby
3. อีกเครื่องกดรีเฟรช ห้องต้องขึ้นเป็นแถว (ห้อง Private ไม่ควรขึ้น) กด JOIN ต้องเข้าห้อง ห้องเต็มต้องแสดง FULL
4. ไม่มีห้องต้องแสดงข้อความว่าง และ Direct IP ยังเข้าได้

## UI · แท็บ Settings ค้างสถานะและแถบ slider · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `UI`

- แท็บหมวดใน `WBP_Settings` ค้างสีเหลือง ใช้ `BP_OnTabChanged` และ `BP_OnSettingsRefreshed` ที่ C++ มีอยู่ อ่านหน้าเริ่มจาก `Switcher_Tabs` ฟังก์ชันใหม่ `ApplyTabStyles`
- slider 14 ตัวอยู่ใน Overlay `Deco_SliderFill_*` พร้อม Progress Bar `Deco_Fill_*` ที่ไม่รับเมาส์ ส่วนที่เติมเป็นสีเหลือง `SyncSliderFills` ใช้ `GetNormalizedValue` และอัปเดตเมื่อค่าเปลี่ยนหรือรีเฟรช ไม่ใช้ Tick ค่าต่ำสุด สูงสุด step และการผูกของ C++ คงเดิม
- ปุ่ม Host, Join (`WBP_MainMenu`) และ Close (`WBP_Settings`, `WBP_JobBoard`) เปลี่ยนจากพื้นเหลืองเป็นพื้นเข้มเหมือนปุ่มอื่น

### Checklist ทดสอบด้วยตนเอง

1. เปิด Settings แท็บ Display ต้องเป็นสีเหลือง คลิกแท็บอื่นแล้วเลื่อนเมาส์ออก แท็บใหม่ค้างเหลือง แท็บเดิมกลับเป็นสีเข้ม
2. ลาก slider ทุกตัวทั้งสองทิศ ส่วนสีเหลืองต้องตามปุ่มเลื่อน ปิดแล้วเปิด Settings ใหม่ ค่าและสีต้องตรงกับค่าที่บันทึก
3. กด Reset Default แล้วดูว่าแถบเหลืองเปลี่ยนตามค่าใหม่
4. ชี้และกดปุ่ม Host, Join, Find, Close และ Reset Default ปุ่มต้องกลับเป็นสีเข้มหลังปล่อย

## UI · ปุ่มเลือกด่านใน Job Board · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `UI`

- ปุ่มด่าน (`WBP_JobEntry.Btn_Select`) และปุ่มความยาก (`Btn_Diff_*`) ใช้ Normal/Hover/Pressed เดิม และค้างสีเหลืองเมื่อถูกเลือก
- อ่านสถานะจาก `SelectedJobId` และ `SelectedDifficulty` ของ `ScrubbyLobbyGameState` ผ่าน `OnJobSelectionChanged` เดิม เพิ่ม `ApplySelectedStyle`, `NormalStyle` และ `SelectedStyle` เท่านั้น ไม่แก้ตรรกะการเลือก
- ไม่มีแถบหรือ slider เลือกระดับ และไม่มีสถานะล็อกด่านในระบบเดิม จึงไม่ได้แก้

### Checklist ทดสอบด้วยตนเอง

1. ใน Lobby เปิด Job Board ชี้ปุ่มด่าน ปุ่มเป็นสีครีมและตัวอักษรเข้ม กดค้างเป็นสีเหลือง
2. ปล่อยแล้วด่านที่เลือกค้างสีเหลือง เลือกด่านอื่น ปุ่มเดิมกลับเป็นสีเข้ม
3. ทำแบบเดียวกันกับ Easy, Medium และ Hard แล้วปิดและเปิด Job Board ใหม่ สีต้องตรงกับที่เลือกไว้

## UI · ปรับภาพลักษณ์ตามแบบอ้างอิง · 14 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `UI` ต่อจาก `a896ade` · รอบแรกแก้ Designer รอบที่สองแก้ layout และเพิ่ม graph เฉพาะ UI ใน `WBP_MainMenu` และ `WBP_MatchHUD`

### แหล่งข้อมูลบน HUD

- ความคืบหน้ารวม: `WeightedCompletedPercent` ผ่าน `UpdateCleaning` เดิม (เสร็จแล้ว) · รายประเภท: `GetStain/Cobweb/GarbageRemainingPercent` (เหลือ)
- แถบงานปัจจุบัน: `GetCleaningProgress` ของเป้าหมายที่ตรงประเภทในระยะ `HeadCleanZone` ขณะ `IsCleaningActive`
- ไอคอน: คราบ `Icon_Mop` · หยากไย่ `Icon_Broom` · ถือถุง, ถัง หรือขยะ `Icon_Garbage` โดยไม่มีแถบ
- ชื่อด่าน: `DA_JobCatalog` เทียบกับชื่อแผนที่ ถ้าไม่พบใช้ `CLEANING TASKS` · ไมค์: `ScrubbyVoiceChatComponent`

### Checklist ทดสอบด้วยตนเอง

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_MainMenu` กด Play แล้ว Back, เปิด Settings จากทั้งสองหน้า และ Exit
2. ลอง Host, Find, Join และ Direct IP ใช้งานได้เหมือนเดิม
3. ใน `Lvl_Test_Cleaning` ดูชื่อด่าน แถบรวม และเปอร์เซ็นต์รายประเภทขณะทำความสะอาด
4. ถือไม้ถูแล้วถูคราบ ไอคอนและแถบต้องขึ้นเฉพาะขณะถู ถือถุงขยะต้องขึ้นเฉพาะไอคอน วางแล้วต้องหาย
5. พูดและปิดไมค์ ความสว่างของไอคอนไมค์ต้องเปลี่ยน ร่ายคาถาแล้วกล่องคำร่ายต้องไม่ทับไอคอนทำความสะอาด

### ข้อจำกัด

- `OnSessionsFound` เดิมแค่ Print รายการห้องจึงว่าง, Join ใช้ index 0 และช่องชื่อห้องยังไม่ถูกส่งให้ Host
- ไม่มีข้อมูลชื่อผู้เล่น, Public/Private และ Room ID จึงไม่ได้เพิ่ม
- `WBP_InteractionCrosshair` มีวงความคืบหน้ากลางจอของตัวเอง และ `Lvl_Test_Cleaning` อาจมี HUD ซ้อนสองชุด เพราะทั้ง `BP_PlayerFoundation` และ `BP_CleaningTaskManager` สร้าง `WBP_MatchHUD`

## PlayerSystem · ระยะจับ, จับช่วย และจุดถือด้านข้าง · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · ผู้เล่นเดียว · Claude Code · `PlayerSystem` ต่อจาก `9917ee2` · `BP_PlayerFoundation` Compile 0 error, 0 warning, lint ไม่พบปัญหา

- **ระยะจับ:** เดิมจับได้เมื่อ Hand Collider (รัศมี 18 cm) ที่ยื่นจากไหล่ราว 31 cm แตะวัตถุ และ crosshair trace ไกล 250 cm แล้วเช็กว่าจุดชนอยู่ใกล้มือ ตอนนี้เมื่อกดเมาส์ `TryAssistedGrab` ใช้ sphere trace จากกล้อง (`GrabAssistTraceRadius` 6 cm) ถ้าโดนของที่จับได้ภายใน `GrabReachDistance` 220 cm จะเรียก `TryOverlapGrab` เดิม ของจึงเข้าจุดถือหรือมือทันที trace ใช้ช่อง Visibility จึงจับทะลุผนังไม่ได้ และไม่สนใจของที่อีกมือถืออยู่
- **รัศมีตรวจจับ:** `GrabDetectionRadius` 22.5 cm (เดิม 18, +25%) ตั้งให้ Hand Collider ทั้งสองข้างตอน BeginPlay
- **Crosshair:** `ReadCrosshairAim` ใช้ `FindGrabTarget` ตัวเดียวกับการจับ แสดง Interactable เมื่ออยู่ใน 220 cm และ Out of Range ถึง `CrosshairOutOfRangeDistance` 330 cm ลบ `IsPointInHandReach` ที่ไม่ใช้แล้ว
- **จุดถือด้านข้าง:** `LeftHoldOffset` / `RightHoldOffset` Y จาก ∓17 เป็น ∓22 cm (+29%) ระยะหน้า 45 cm และความสูง −30 cm คงเดิม ของสองมือยังอยู่ตรงกลางด้านล่าง
- `HoldDistance` 170 ใช้เฉพาะ `UpdateGrabTargets` ของ physics-handle grab เดิมซึ่ง input ปัจจุบันไม่ได้เรียก จึงไม่แก้
- ค่าใหม่อยู่ในหมวด `ScrubbyBoo|Interaction`

### Checklist ทดสอบด้วยตนเอง

1. เล็งของที่ระยะ 1–2 เมตรแล้วกดเมาส์ซ้ายหรือขวา ของควรเข้ามืออย่างถูกข้าง crosshair เป็นวงกลมก่อนกด
2. เล็งของที่ไกลกว่า 2.2 เมตร crosshair ควรเป็นจุดจาง และกดแล้วไม่จับ เล็งของหลังผนังแล้วต้องจับไม่ได้
3. จับสองมือ ปล่อยทีละมือ ลากถังขยะ และกด Ctrl ค้าง
4. ของที่ถือควรอยู่ชิดขอบจอมากขึ้นและไม่บัง crosshair

### ไม้ถูและ crosshair (รอบถัดมา)

- `BP_Mop` implement `BPI_HeldItemPresentation` แล้ว `UpdateHeldItemView` หมุนไม้ถูรอบ `GripPointA` ที่มือ ใช้ floor trace ใต้มือคำนวณมุมเอียงให้หัวไม้ถูแตะพื้นด้านหน้า หันด้ามเข้าหาจอจากฝั่งมือที่ถือ (กลับด้านซ้าย/ขวา) และวาง `MopHead` กับ `HeadCleanZone` ให้ขนานพื้น เมื่อกด F จะใช้ `HandScrubOffset` กวาดหัวไม้ถูจริงซ้ายขวา จึงสัมผัสคราบตรงกับภาพ เมื่อปล่อย `CheckMopReleased` คืนมุมหัวไม้ถู ค่าอยู่ใน `ScrubbyBoo|Mop Presentation`: `MopInwardYaw` 10°, `MopMinTilt` 20°, `MopMaxTilt` 70°, `MopHeadFloorClearance` 3 cm, `MopScrubSweepAngle` 12°, `MopScrubOffsetReference` 6
- `WBP_InteractionCrosshair` ขยายทั้งชุดด้วย `CrosshairScale` 1.8 (RenderScale ของ `RootCanvas` ใน PreConstruct ไม่ชนกับ animation ของ `CrosshairStates`) เส้นหนาขึ้นราว 30% และทุกชิ้นมีขอบดำโปร่ง 55% ความหนาเส้นกำหนดในขนาดของแต่ละชิ้น ยังไม่ได้เปิดเป็นตัวแปร `StrokeThickness`

### ข้อจำกัดที่ทราบ

- ยังไม่ได้รัน PIE ค่ามุมไม้ถูและขนาด crosshair เป็นค่าตั้งต้น

## PlayerSystem · ซ่อนตัวใน FPS, ถือของแบบอิงกล้อง และ Interaction Crosshair · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · ผู้เล่นเดียว · Claude Code รับช่วงจาก Codex · `PlayerSystem` ฐาน `282961c` · UE 5.6.1 · Unreal MCP พอร์ต 3000 (`C:\Users\masap\GameLab`)

งานนี้นำการแก้ Player ที่ค้างจาก `PlayerSystem` เดิมกลับมาที่ระดับกราฟบนฐานรวม `282961c` สำรองไฟล์ไว้ที่ `Documents/ScrubbyBoo-PlayerBackup-20261201-105857` และ `Documents/ScrubbyBoo-SyncBackup-20261201-110934` พร้อม manifest SHA-256 และเก็บ stash เดิมไว้ครบ

- **ซ่อนตัวใน FPS:** `CharacterMesh0` ใช้ `Owner No See` ทั้งตัว และตั้ง `VisibilityBasedAnimTickOption = AlwaysTickPoseAndRefreshBones` เพื่อให้ animation, physical animation, IK และ Hand Colliders ทำงานต่อขณะมองไม่เห็น ปุ่ม V สลับ `Owner No See` ตามกล้องและทำงานเฉพาะตัวละครที่ควบคุมในเครื่อง ลบ `FirstPersonVisualMesh`, `SetFirstPersonArmVisible`, `SetFirstPersonVisualActive`, โหนด `Hide Bone by Name` ที่ `neck_01`, ตัวแปร `FirstPersonHiddenBone` และ `ABP_MainChaFirstPersonView` ซึ่งไม่มีการอ้างอิงแล้ว
- **ถือของแบบอิงกล้อง:** ของทั่วไปที่จับด้วยมือซ้ายหรือขวาติดกับ `LeftHoldPoint` หรือ `RightHoldPoint` ใต้ `FirstPersonCamera` ของที่จับสองมือใช้ `TwoHandHoldPoint` ตรงกลางด้านล่าง `UpdateGenericHeldPoint` ขยับจุดถือด้วย interpolation และ sphere trace กันทะลุผนัง จึงไม่ขึ้นกับแขนที่ย้วย มือของตัวละครภายนอกใช้ IK ไปยังจุดบนผิวของวัตถุที่ใกล้ไหล่ข้างนั้นที่สุด ปล่อยมือทีละข้างได้ และคืน collision กับ physics เดิมเมื่อปล่อย
- **อุปกรณ์ Cleaning:** ยังติดกับ Hand Collider ตาม grip เดิมเพื่อให้หัวไม้ถูถึงพื้นและ F scrub ทำงานเหมือนเดิม จุดอ้างอิงไหล่ของ Hand Collider เปลี่ยนจาก socket ที่ขยับตามฟิสิกส์เป็นตำแหน่งไหล่ที่บันทึกตอน BeginPlay ใน mesh space ถังขยะยังลากบนพื้นด้วย physics handle และไม่ติดกับจุดถือ
- **`WBP_InteractionCrosshair`** (`/Game/ScrubbyBoo/Blueprints/Player/UI/`) แสดงจุดสีขาวกลางจอ 7 สถานะ คือ Idle, Interactable, Reaching, Holding, Dragging, Cleaning (วงความคืบหน้า 12 ช่อง) และ Out of Range เปลี่ยนสถานะด้วย animation 0.12 วินาที `UpdateInteractionCrosshair` ทำงานผ่าน timer ทุก `CrosshairUpdateInterval` (0.05 วินาที) เฉพาะผู้เล่นในเครื่อง ใช้ `ReadCrosshairAim`, `IsPointInHandReach`, `SampleInteractionCleaning`, `GetDraggedBin` และสถานะมือเดิม ไม่ใช้ Event Tick หรือ UMG binding ซ่อนเมื่อใช้กล้อง V และลบ widget เมื่อ Pawn ถูกทำลาย Cleaning Task HUD ไม่ถูกแก้
- `BPI_HeldItemPresentation.UpdateHeldItemView` เป็นจุดต่อให้อุปกรณ์กำหนดภาพ FPS ของตัวเอง `DispatchHeldItemView` เรียกให้ทุกครั้งที่ถือ อุปกรณ์ Cleaning ยังไม่ได้ implement interface นี้เพราะเป็น asset ของ Cleaning

| ค่าใน `BP_PlayerFoundation` | หมวด | ค่าเริ่มต้น |
| --- | --- | --- |
| `LeftHoldOffset` / `RightHoldOffset` | `ScrubbyBoo\|Object Holding` | `(0, -17, -30)` / `(0, 17, -30)` cm จากกล้อง |
| `TwoHandHoldOffset` | `ScrubbyBoo\|Object Holding` | `(0, 0, -33)` cm |
| `HoldForwardDistance` | `ScrubbyBoo\|Object Holding` | `45` cm |
| `HoldRotationOffset` | `ScrubbyBoo\|Object Holding` | `(0, 0, 0)` |
| `HoldPositionInterpSpeed` / `HoldRotationInterpSpeed` | `ScrubbyBoo\|Object Holding` | `18` / `18` |
| `CrosshairUpdateInterval` | `ScrubbyBoo\|Crosshair` | `0.05` วินาที |
| `HoldDistance` | `ScrubbyBoo\|Grab` | คืนเป็น `170` สำหรับการจับด้วย physics handle เดิม |

### Checklist ทดสอบด้วยตนเอง

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` ใน Standalone PIE ผู้เล่นเดียว มองรอบตัวและก้มดูพื้น ไม่ควรเห็นส่วนใดของตัวละคร รวมแขนและมือ
2. กด V ควรเห็นตัวละครครบทั้งหัว หู ลำตัว แขน และขา พร้อมท่ายื่นแขน crosshair ต้องหายไป กด V อีกครั้งเพื่อกลับ FPS
3. จับของทั่วไปด้วยเมาส์ซ้ายและขวา ของควรอยู่ฝั่งเดียวกับมือ จับชิ้นเดียวกันสองมือแล้วควรอยู่ต่ำตรงกลาง ก้มและเงยแล้วตำแหน่งบนจอควรคงที่ ปล่อยทีละมือแล้ววัตถุกลับมาใช้ physics
4. ใช้ไม้ถู ไม้กวาดหยากไย่ กด F ถู เก็บขยะ และลากถังขยะ ระบบ Cleaning และ HUD ต้องทำงานเหมือนเดิม
5. ดู crosshair ทั้ง 7 สถานะ และกด Left Ctrl ค้างขณะถือของ

### ข้อจำกัดที่ทราบ

- ยังไม่ได้รัน PIE ตาม Implementation Only ค่า offset เป็นค่าตั้งต้นและอาจต้องปรับหลังเมษาทดสอบ
- อุปกรณ์ Cleaning ยังใช้ตำแหน่งตาม Hand Collider จึงขยับขึ้นลงบนจอเมื่อก้มหรือเงย หากต้องการภาพ FPS แยก ต้องให้ฝั่ง Cleaning implement `BPI_HeldItemPresentation`
- จุดถืออิงกล้องอัปเดตเฉพาะผู้เล่นในเครื่อง งาน multiplayer และ replication อยู่นอกขอบเขต
- `BP_PlayerFoundation` บน `CleaningSystem` ยังอ้าง `ABP_MainChaFirstPersonView` ให้ใช้ไฟล์ Player จาก `PlayerSystem` เมื่อรวม branch

## MainCha · การแสดงแขนในมุมบุคคลที่หนึ่ง

**IMPLEMENTED - PENDING MANUAL TEST** · ผู้เล่นเดียว · Codex · `CleaningSystem` ฐาน `5d487155fd3899b1f3a8b777108cc51156b11e94`

- `MainCha1` มี LOD เดียวและสอง material sections คือ `Body` ซึ่งรวมลำตัวกับแขน และ `Eye` ส่วน `Body` เป็น Opaque และไม่มี mask แยกแขน
- `BP_PlayerFoundation` เพิ่ม `FirstPersonVisualMesh` โดยใช้ skeletal mesh asset เดิม คัดลอกท่าจาก mesh หลักหลังฟิสิกส์ ไม่มี collision, overlap, simulation หรือเงาของตัวคอมโพเนนต์ เมื่อกด V เข้า debug camera จะแสดง mesh หลักเต็มตัวและหยุด tick ของคอมโพเนนต์แสดงผล
- `ABP_PlayerGrabIK` ส่งสถานะไปยัง `ABP_MainChaFirstPersonView` เฉพาะเมื่อสถานะของมือเปลี่ยน เห็นมือข้างที่เอื้อม จับ หรือลาก และเห็นมือที่ร่วมถูด้วย F ใช้กติกาเดียวกันขณะย่อ เมื่อปล่อย จะซ่อนหลัง IK ลดถึงเกณฑ์เดิม 0.02
- การซ่อนใช้ scale บน pose สำหรับแสดงผลของ `ABP_MainChaFirstPersonView` เท่านั้น Mesh หลัก, Physics Asset, IK targets, Hand Colliders, grip และ texture เดิมคงค่าเดิม

### ทดสอบการแสดงแขนด้วยตนเอง

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` ใน Standalone PIE ผู้เล่นเดียว เดินและมองในมุมบุคคลที่หนึ่ง ควรไม่เห็นแขนลอยผ่านกล้อง กดเมาส์ซ้าย/ขวาทีละข้างและพร้อมกัน แล้วดูจังหวะลดแขนตอนปล่อย
2. จับของด้วยหนึ่งและสองมือ ลากถัง และกด F ทั้งมือว่างและขณะถืออุปกรณ์ ทำซ้ำระหว่างกด Left Ctrl ค้าง ตรวจว่ามือที่ใช้งานยังเห็นและจุดจับคงเดิม
3. กด V ขณะว่าง จับ และถู ตรวจว่าเห็นตัวเต็มและแขนยังมี floppy physics สลับกลับไปตรวจว่าการซ่อนแขนกลับมาตรงกับสถานะปัจจุบัน

Compile และ Save ผ่านทั้งสาม Blueprint จุดต่อไหล่ของ mesh แสดงผลและจังหวะซ่อนแขนยังรอตรวจในเกม

## MainCha · ฟิสิกส์แขนและกดค้างเพื่อย่อ

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Codex · `CleaningSystem` ฐาน `401abff331ad4aa346be687d1cf5e6687132a5b9`

- WorkPlan V1 หน้า 9 ใช้ฟิสิกส์ตัวและการเอื้อมโดยคงการเดินและเล็งที่ควบคุมได้ การย่อแบบกดค้างและมุมเอื้อมเป็นเกณฑ์รอบนี้จากเมษา
- เริ่มจาก `401abff` ซึ่งบันทึกการ import MainCha, Player และแผนที่ไว้แล้ว ทั้ง Git และ Unreal Editor ไม่มีการแก้ค้างใน asset ที่ระบุตอนเริ่มรอบนี้
- ตรวจ dependency ของ `BP_PlayerFoundation`, `ABP_PlayerGrabIK`, `MainCha1`, `Material/Body`, `Material/Eye` และ `Lvl_Test_Cleaning` ในขอบเขตนี้ไม่มีการอ้างถึง `Main_Cha` เดิม ชุด `/Game/ScrubbyBoo/Art/Characters/MainCha/` ใช้ `MainCha1`, `MainCha_Skeleton`, `MainCha_PhysicsAsset` และวัสดุ Body/Eye ที่ชี้ไปยัง texture Cha_Body/Cha_Eye ส่วน animation ยังใช้ความเข้ากันได้กับ `SK_Mannequin` ที่ตั้งไว้ใน skeleton

| ประเด็น | ผลตรวจและการแก้ |
| --- | --- |
| แขนติดและคืนฟิสิกส์ | `SetHandExtended` สั่งฟิสิกส์แขนซ้ำกับ AnimBP และคืนฟิสิกส์ระหว่าง IK ยังมีน้ำหนัก ถอดคำสั่งซ้ำออก แล้วให้ AnimBP คืนฟิสิกส์เมื่อมือไม่มี contact และ alpha ลดถึง 0.02 |
| ข้อไหล่ | MainCha ใช้ไหล่ `upperarm_l/r` มี body ที่ไหล่และมือ ข้อแขนใน Physics Asset ต่อจากไหล่ไปมือโดยไม่มี body ที่ข้อศอก ท่าอ้างอิงใกล้ T-pose และค่า runtime เดิมจำกัดการห้อยที่ 62° ปรับเฉพาะ Swing2 ของไหล่เป็น 100° ที่ BeginPlay คง Swing1 62°, twist 35° และ constraint มือ–ไหล่ ไม่มีการแก้ Physics Asset หรือปิดคู่ collision เพราะยังไม่มีผลทดสอบที่ชี้ว่าคู่ใดชนค้าง |
| เอื้อมเฉียง | ใช้ไหล่จริงและความยาวแขนเดิม ขยับ Hand Collider ไปเป้าที่คำนวณได้ก่อนเปิด overlap ยังคง grip หลัก/รองและเส้นทางลากถัง กล้องบุคคลที่หนึ่งติด Capsule ที่ (-8, 0, 44) เพื่อให้มือเข้ากรอบขึ้น มุมยกแขนขณะยืน 42° blend ไป 0° ตอนย่อเพื่อก้มเอื้อมตามกล้อง |
| ย่อ | Left Ctrl เรียก Crouch/UnCrouch ระบบเช็กพื้นที่เหนือ Capsule ก่อนยืน ใช้สถานะจาก Character Movement ใน AnimBP ลด pelvis 34 หน่วยใน mesh space แล้วให้ Two Bone IK งอขาโดยอิง `ik_foot_l/r` กล้องลดตาม Capsule และ interpolate offset เพิ่มตามท่า ไม่มี Event Tick ใหม่ |

**ค่าปรับได้** · `BP_PlayerFoundation` → Class Defaults → `ScrubbyBoo|Arm Reaching`: `LeftReachSideAngle` 25°, `RightReachSideAngle` 25°, `ReachVerticalOffset` 42°, `ReachDistanceMultiplier` 0.97, `ReachBlendSpeed` 12, `ReleaseBlendSpeed` 6 · `ScrubbyBoo|Crouch`: `CrouchCameraOffset` -8 cm, `CrouchTransitionSpeed` 10 · Character Movement: `CrouchedHalfHeight` 52 cm (ยืน 88, รัศมี 34), `MaxWalkSpeedCrouched` 360 cm/s (ยืน 600)

**Asset ที่แก้** · `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` และ `/Game/ScrubbyBoo/Blueprints/Player/ABP_PlayerGrabIK` · Compile และ Save ผ่านทั้งสองรายการ · แผนที่ `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` เปิดอยู่และไม่มีการแก้แผนที่ในรอบนี้ · ไม่มี PIE หรือภาพ viewport

### ทดสอบ MainCha ด้วยตนเอง

1. เข้า Standalone PIE ผู้เล่นเดียวใน `Lvl_Test_Cleaning` เดินด้วย WASD มองด้วยเมาส์ และกด V ตรวจสเกล เท้า วัสดุ หัวและลำตัว
2. กดเมาส์ซ้าย/ขวาทีละข้างและพร้อมกัน ตรวจว่าแขนเฉียงออกจากตัว ข้อศอกเกือบตรง มือเข้ากรอบและไม่ติดหัวหรือไหล่ ปล่อยแล้วตรวจว่าแขนห้อยกลับโดยไม่กระตุก
3. กด Left Ctrl ค้าง เดินและก้มจับขยะ ลองปล่อย Ctrl ใต้เพดานเตี้ยแล้วเดินออก ตรวจว่าแคปซูลยืนเมื่อมีที่ว่าง และลองย่อขณะถืออุปกรณ์หรือจับด้ามถัง
4. จับเครื่องมือสองมือแล้วปล่อยทีละข้าง ทดลอง F กับม็อบและไม้กวาด ลากถัง เก็บขยะ และดูว่า HUD อัปเดตในหมวดเดิม

**ยังต้องยืนยันในเกม** · ระยะมือถึงขยะที่เตี้ยมาก การวางเท้าในท่าย่อ มุมมองมือที่อัตราส่วนจอต่างกัน และการชนตัวเองของแขน/หัวขณะคืนฟิสิกส์

## ตัวละครเวอร์ชันใหม่และการเหยียดแขนเฉียงข้าง

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Claude Code · `CleaningSystem` ฐาน `5b9be94`

**ตัวละครที่ใช้** · `/Game/ScrubbyBoo/Art/Characters/MainCha/MainCha1` (SkeletalMesh เดียวในโฟลเดอร์), `MainCha_Skeleton`, `MainCha_PhysicsAsset`, `Material/Body`, `Material/Eye`, `Texture/Cha_Body`, `Texture/Cha_Eye` · `BP_PlayerFoundation` ชี้ mesh นี้แล้ว (เมษาตั้งไว้) · mesh, skeleton และ physics asset ยังไม่ถูก save ตอนเริ่ม จึง save และ commit รอบนี้

**ที่ตรวจพบ**

- Skeleton 87 bone ชื่อและลำดับเหมือนเวอร์ชันก่อน แขน: `spine_05` → `clavicle_l/r` (3.5) → `upperarm_l/r` (8.5) → `lowerarm_l/r` (14.32) → `hand_l/r` (14.34) แกน X ตามกระดูก (ขวาเป็น -X) ไหล่ราว (±9, 0.8, 88) ใน mesh space แขนถึงข้อมือ 28.7 cm (31.5 cm หลังสเกล 1.1)
- mesh ใหม่สูงประมาณ 153.5 cm ที่สเกล 1 (เดิม 161) ขอบล่างต่ำกว่าจุดกำเนิด 1.7 cm
- Physics Asset ใหม่ 13 body: `pelvis`, `spine_01`, `spine_03`, `spine_05`, `upperarm_l/r`, `hand_l/r`, `head` (52 kg), `calf_l/r`, `foot_l/r` ไม่มี clavicle, lowerarm, neck, thigh
- การ import ใหม่รีเซ็ต Compatible Skeletons และ Translation Retargeting ของ skeleton เป็นค่าเริ่มต้น
- วัสดุ `Body`/`Eye` ใช้ texture `Cha_Body`/`Cha_Eye` ต่อ Base Color แบบ Opaque อยู่แล้ว ไม่มี map อื่นในโฟลเดอร์

**แก้ไข**

| Asset | การเปลี่ยนแปลง |
| --- | --- |
| `MainCha_Skeleton` | Compatible Skeletons = `SK_Mannequin` · Retargeting root = Animation, pelvis = AnimationScaled, อื่น = Skeleton |
| `Cha_Body`, `Cha_Eye` | LOD group = Character (sRGB/TC_Default ถูกต้องอยู่แล้ว) |
| `BP_PlayerFoundation` | Mesh Z -86 (เดิม -84) สเกล 1.1 Yaw -90 สูง ~169 cm ใน capsule 176 · กล้อง (4, 0, 56) · BeginPlay คำนวณ `ArmReachLength` จากระยะ socket `upperarm_l`→`lowerarm_l`→`hand_l` จริง · ฟังก์ชันใหม่ `UpdateFreeReachTarget(bLeft)` เรียกจาก `ReadHandIKTarget` ทุกครั้งที่ Animation Blueprint อัปเดต (ไม่มี Tick ใหม่): เมื่อแขนเหยียดหรือกด F วาง Hand Collider ที่ `ไหล่จริง (upperarm socket) + ทิศ × ArmReachLength × ReachDistanceMultiplier + scrub offset` ทิศ = `Normalize((Forward·cos(side) + Right·sin(side))·cos(vertical) + Up·sin(vertical))` จากเวกเตอร์ของกล้อง โดย side ซ้าย = −LeftReachSideAngle ขวา = +RightReachSideAngle · F scrub เก็บค่า `HandScrubOffset` (แกนกล้อง) แทนการย้าย collider ตรง · physical animation: drive ของ `spine_01`, joint limit `spine_01/03/05` แบ่ง `MaximumForwardSpineBend` เป็น 3 ส่วน, limit ไหล่กลับไปที่ `upperarm_l/r` |
| `ABP_PlayerGrabIK` | alpha ของ IK แต่ละแขน interp ด้วย `FInterpTo` (`ReachBlendSpeed` ตอนเหยียด, `ReleaseBlendSpeed` ตอนปล่อย) · เรียก `SetGrabArmPhysics` เฉพาะตอนสถานะเปลี่ยน (`bLeftReaching`/`bRightReaching`) · Two Bone IK ไม่ยืด joint target ใต้ไหล่ (คงจากรอบก่อน) |

**ค่าปรับได้** · Class Defaults → `ScrubbyBoo|Arm Reaching`: `LeftReachSideAngle` 25°, `RightReachSideAngle` 25°, `ReachVerticalOffset` 30° (มุมยกแขนเหนือแนวมองของกล้อง), `ReachDistanceMultiplier` 0.97 (ข้อศอกงอเล็กน้อย ห้ามเกิน 1.0), `ReachBlendSpeed` 12, `ReleaseBlendSpeed` 6

**สถานะแขน**

- **Idle**: alpha IK เข้าใกล้ 0 body `upperarm`/`hand` จำลองฟิสิกส์ แขนห้อยแบบ floppy
- **Reaching**: กดเมาส์ปิดฟิสิกส์จาก `clavicle` ลงไปเฉพาะแขนนั้น collider ไปอยู่ตามทิศเฉียงจากไหล่จริง Two Bone IK หมุนแขนจากไหล่ แขนเกือบตรง ซ้ายและขวาแยกกันไม่ไขว้
- **Grabbing**: ของที่จับติดกับ collider ของมือหลักจึงอยู่ที่มือ มือรองตาม `GripPointB` ของเครื่องมือ ลากถังใช้ `GripPoint` ของถังเหมือนเดิม
- **Release**: เปิดฟิสิกส์แขนกลับ alpha IK ลดลงตาม `ReleaseBlendSpeed`

### Checklist ทดสอบด้วยตนเอง

1. กดเมาส์ซ้ายค้าง แขนซ้ายยกจากไหล่ เหยียดไปหน้าเฉียงซ้าย ข้อศอกเกือบตรง กดขวาค้างเฉียงขวา กดพร้อมกันแขนแยกจากกัน ก้มมองแล้วมือเห็นได้ชัด
2. มองต่ำและสูงระหว่างเหยียด แขนตามทิศมอง ปล่อยปุ่มแล้วแขนค่อยกลับไปห้อย
3. จับเครื่องมือ ขยะ และด้ามถัง มือตรงจุดจับ F ถูได้ทั้งตอนว่างและถือ ทำความสะอาด, ถังขยะ และ HUD ทำงานเหมือนเดิม กด V เห็นตัวละครครบ

### ข้อจำกัดที่ทราบ

- แขนยาว 31.5 cm แต่ไหล่อยู่ต่ำกว่าตา ~45 cm มองตรงจึงเห็นมือได้ยาก ต้องก้มมองประมาณ 30° ขึ้นไป หรือเพิ่ม `ReachVerticalOffset`
- ระยะเอื้อมจริงสั้น (ประมาณ 30 cm จากไหล่)
- Release ยังเปิดฟิสิกส์ทันทีตอนปล่อย การ blend ของ alpha อาจถูกฟิสิกส์บังบางส่วน
- `UpdateFreeReachTarget` ทำงานเมื่อ Animation Blueprint อ่านจุดเป้า แขนที่ไม่ได้เหยียดไม่คำนวณ
- ค่าทั้งหมดยังไม่ได้ทดสอบในเกม

## การเหยียดแขนเต็มของ MainCha

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Claude Code · `CleaningSystem` ฐาน `f448ade`

**โครงแขนจริงของ MainCha** (ตำแหน่ง local จาก skeleton, หน่วย cm ก่อนสเกล 1.1): `spine_05` → `clavicle_l` (3.5) → `upperarm_l` (8.5) → `lowerarm_l` (14.32) → `hand_l` (14.34) และฝั่งขวา `clavicle_r` → `upperarm_r` → `lowerarm_r` → `hand_r` ใช้แกน local X ตามแนวกระดูก (ฝั่งขวาเป็น -X) มี twist bone `upperarm_twist_01/02`, `lowerarm_twist_01/02` · ท่าอ้างอิงเป็น T-pose: ไหล่ (`upperarm`) อยู่ราว x ±9, z 88 ใน mesh space และมือ (`ik_hand_l/r`) ราว x ±37.6, z 88–89 · ข้อศอกงอในท่าอ้างอิง 9.5° · ความยาวแขนถึงข้อมือ 28.7 cm (31.6 cm หลังสเกล) · Physics body ของแขนมีเฉพาะ `clavicle_l/r` และ `hand_l/r` (constraint `hand` ↔ `clavicle`) ไม่มี body ของ upperarm/lowerarm

**สาเหตุข้อศอกงอ**

1. `SetGrabArmPhysics` ปิดฟิสิกส์ตั้งแต่ `upperarm` ลงไป ซึ่งใน MainCha คือ body `hand` อย่างเดียว ส่วน body `clavicle` ยังจำลองฟิสิกส์ (blend 1) จึงดึงไหล่/ท่อนแขนไปตามฟิสิกส์ขณะที่มือถูก IK ตรึงไว้ ท่อนแขนที่ไม่มี body เลยดูเหมือนพับที่ข้อศอก
2. Joint target ของ Two Bone IK เป็นค่าของ Manny (component space 55, -15, 97) อยู่หลังและนอกแนวแขน MainCha
3. รอบก่อนเปิด stretching 1.3 และวาง Hand Collider ห่างเกินแขนจริง

**การแก้ไข**

| Asset | การเปลี่ยนแปลง |
| --- | --- |
| `ABP_PlayerGrabIK` | Two Bone IK `hand_l`/`hand_r` ปิด stretching (`MaxStretchScale` 1.0) ไม่เปลี่ยนสัดส่วน · Joint target component space ซ้าย (22, 0, 60) ขวา (-22, 0, 60) ใต้ไหล่ ข้อศอกจึงงอลงเล็กน้อยเมื่อเป้าอยู่ใกล้ · เรียก `SetGrabArmPhysics` ด้วย `clavicle_l`/`clavicle_r` |
| `BP_PlayerFoundation` | `SetHandExtended` เรียก `SetGrabArmPhysics` ด้วย `clavicle_l`/`clavicle_r` ทั้งไหล่และมือจึงตาม IK ระหว่างเหยียด · Hand Collider ซ้าย (30.5, -9, -32) ขวา (30.5, 9, -32) จากกล้อง รัศมี 18 ห่างจากไหล่ประมาณ 35.6 cm = ความยาวแขนถึงข้อมือ 31.6 + ฝ่ามือ 4 เป้าจึงเกินข้อมือเล็กน้อย แขนเหยียดตรงตั้งแต่ไหล่ และวัตถุที่จับอยู่ที่ระดับฝ่ามือ |

- **Idle**: alpha IK เป็น 0 body `clavicle` และ `hand` จำลองฟิสิกส์ตามค่า Physical Animation เดิม แขนห้อยแบบ floppy
- **Reaching**: กดเมาส์ซ้าย/ขวา `SetHandExtended` ปิดฟิสิกส์ของ `clavicle` ลงไปเฉพาะแขนนั้น ABP ตั้ง alpha 1 และ Two Bone IK หมุน `upperarm` จากไหล่ไปหา Hand Collider แขนตรง ลำตัวและหัวยังใช้ฟิสิกส์เดิม · F scrub ขยับ collider แขนจึงส่ายทั้งแขน
- **Grabbing**: IK เดิมยังชี้ไปที่ collider หรือ `GripPointB` ของเครื่องมือ ถ้าจุดจับใกล้กว่าแขน ข้อศอกงอลงตาม joint target · การ attach/release เดิมไม่เปลี่ยน
- ปล่อยเมาส์: alpha กลับเป็น 0 และเปิดฟิสิกส์แขนกลับทันที ฟิสิกส์จะพาแขนกลับท่าห้อย
- เมษาจัด material/texture ใหม่ใน Editor (`Main_Cha/Material/Body`, `Eye` และ `Main_Cha/Texture/Cha_Body`, `Cha_Eye`) และลบ `MI_MainCha_*`, `T_MainCha_BaseColor` เดิม รอบนี้ commit ตามสถานะนั้นโดยไม่แก้

### Checklist ทดสอบด้วยตนเอง

1. กดเมาส์ซ้ายค้าง แขนซ้ายยกจากไหล่และเหยียดไปข้างหน้า ข้อศอกเกือบตรง กดขวาค้างแขนขวาเหมือนกัน กดทั้งสองพร้อมกันได้อิสระ (ก้มมองเล็กน้อยเพื่อเห็นมือ)
2. ปล่อยปุ่มแล้วแขนกลับห้อยแบบ floppy ลำตัวและหัวยังโยกตามเดิม
3. จับม็อบ ไม้กวาด ขยะ และด้ามถัง มือต้องอยู่ที่จุดจับ จับเครื่องมือสองมือได้ F ถูได้ ถังลากได้ HUD ทำงาน

### ข้อจำกัดที่ทราบ

- แขน MainCha สั้นเทียบกับระยะตา–ไหล่ (~44 cm) มือที่เหยียดจึงอยู่ต่ำกว่าขอบล่างของจอเมื่อมองตรง ต้องก้มมองจึงเห็น
- ระยะจับสั้นลง (collider ห่างกล้อง ~30 cm แนวนอน)
- การกลับสู่ท่าห้อยไม่มี blend เวลา เพราะ alpha IK และการเปิดฟิสิกส์เป็นแบบทันที
- ไม่มีการหมุน `clavicle` แยก การยกไหล่มาจาก `upperarm` ใน Two Bone IK
- ค่าตำแหน่งคำนวณจาก skeleton ยังไม่ได้ทดสอบในเกม

## ตัวละครหลัก MainCha

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `06f74a3` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (14 รายการ, 0 error) และ Save แล้ว

**ตรวจพบ**

- path จริงคือ `/Game/ScrubbyBoo/Art/Characters/Main_Cha/` (ไม่ใช่ `/Game/Art/Character/Main_Cha`) · SkeletalMesh `MainCha1`, Skeleton `MainCha_Skeleton`, Physics Asset `MainCha_PhysicsAsset`, Material `Body`, `Eye` · ไฟล์ทั้งหมดยังไม่ถูก save ลงดิสก์ตอนเริ่มงาน
- Skeleton มี 87 bone ชื่อเดียวกับ UE5 Mannequin (`pelvis`, `spine_01`–`05`, `clavicle`, `upperarm`, `hand`, `neck_01`/`02`, `head`, ik bones) แต่สัดส่วนสั้นกว่า (pelvis 59 cm เทียบ Manny 96 cm, แขนบน+ล่าง 28.7 cm) bounds ที่สเกล 1 สูงประมาณ 161 cm หัวใหญ่แบบ chibi
- Physics Asset มี 11 body: `pelvis`, `spine_03`, `clavicle_l/r`, `hand_l/r`, `head`, `thigh_l/r`, `foot_l/r` ไม่มี body ของ spine อื่น, upperarm, lowerarm และ neck · `head` มวล 70 kg
- สาเหตุสเกล/สัดส่วนผิด: mesh ใช้ `ABP_Unarmed` ของ Manny ขณะที่ทุก bone ของ `MainCha_Skeleton` ตั้ง Translation Retargeting = Animation จึงรับระยะ bone ของ Manny ทำให้สัดส่วนบิด และ mesh ยังใช้ transform ของ Manny (Z -88) เท้าจึงจมประมาณ 4 cm
- สาเหตุหัวหาย: ไม่ใช่วัสดุ (Body/Eye เป็น Opaque ไม่มี opacity) แต่เป็นกราฟ V ที่ Claude เพิ่มเมื่อรอบ F scrub ต่อสลับกัน: เข้ากล้องดีบักแล้ว `HideBoneByName(neck_01)` และกลับมุมบุคคลที่หนึ่งแล้ว `UnHideBoneByName` พร้อม `SetOwnerNoSee(true)`
- สาเหตุวัสดุผิด: FBX ฝัง texture ไว้หนึ่งไฟล์ ตอน import ถูกแตกเป็น `Desktop/MainCha.fbm/MainCha.fbm` (PNG 1024² แต่ไม่มีนามสกุล) Unreal จึงไม่สร้าง texture และ `Body`/`Eye` ใช้ `DiffuseColorMap` = `/Engine/EngineResources/DefaultTexture` (ลายตารางเทา) · ไม่มี Normal, Roughness, Metallic, AO หรือ Opacity map ใน FBX/ไฟล์ที่พบ (`Desktop/MainCha.fbx`, `Desktop/MainCha.fbm/`, `Downloads/MainCha.blend`)

**แก้ไข**

| Asset | การเปลี่ยนแปลง |
| --- | --- |
| `BP_PlayerFoundation` | Mesh = `MainCha1` (ที่เมษาตั้งไว้ใน Editor) สเกล 1.1 (สูง ~177 cm พอดี capsule 176 cm), Location (0, 0, -84) ให้เท้าแตะพื้น, Rotation Yaw -90 · capsule ไม่เปลี่ยน · `FirstPersonCamera` (4, 0, 59) ระดับตา (เดิม 64) · Hand Collider (40, ±18, -24) รัศมี 24 (เดิม 90/±16/-32 รัศมี 40) ให้อยู่ในระยะแขน · V: เข้ามุมบุคคลที่หนึ่ง → `HideBoneByName(neck_01)`, เข้ากล้องดีบัก → `UnHideBoneByName` และ `SetOwnerNoSee` false ทั้งสองทาง · BeginPlay `SetMassOverrideInKg(head, HeadMassKg = 6)` (runtime ไม่แก้ Physics Asset) · joint limit: `spine_03` ใช้ `MaximumForwardSpineBend` เต็มค่า (24°) เพราะเป็น joint เดียวของลำตัว, แขนใช้ `hand_l`/`hand_r` (เดิม upperarm ไม่มี constraint) · `ConfigureUpperBodyDrives` เพิ่ม drive ของ `head` ด้วยค่า neck เดิม |
| `ABP_PlayerGrabIK` | Two Bone IK ทั้งสองมือ `bAllowStretching` true, `MaxStretchScale` 1.3 เพื่อให้แขนสั้นของตัวละครเอื้อมถึงจุดจับ |
| `MainCha_Skeleton` | Compatible Skeletons = `SK_Mannequin` (ให้ `ABP_Unarmed` และ `ABP_PlayerGrabIK` เดิมใช้ได้) · Translation Retargeting: root = Animation, pelvis = AnimationScaled, ที่เหลือ = Skeleton |
| `T_MainCha_BaseColor` (ใหม่) | import จาก PNG ฝังใน FBX · sRGB on, TC_Default, LOD group Character, 1024² |
| `MI_MainCha_Body`, `MI_MainCha_Eye` (ใหม่) | Instance ของ `Body`/`Eye` เดิม · Body ใช้ `T_MainCha_BaseColor` · Eye ใช้ `DiffuseColorMapWeight` 0 (สีดำจากค่าคงที่เดิม แทนลายตาราง) · กำหนดเป็น slot Body/Eye ของ `MainCha1` (UV channel 0 เดิม) |
| `MainCha1`, `MainCha_PhysicsAsset`, `Body`, `Eye` | save ครั้งแรกเพื่อ commit · Physics Asset และ material แม่ไม่ถูกแก้ |

- ปุ่มเดิมทั้งหมด: WASD · เมาส์มอง · เมาส์ซ้าย/ขวาเหยียดและจับ · F ถู · V กล้องดีบัก

### Checklist ทดสอบด้วยตนเอง

1. เริ่ม `Lvl_Test_Cleaning` ตรวจว่ามุมบุคคลที่หนึ่งไม่มีหัว/คอบัง กด V เห็นตัวละครครบรวมหัว สีผิวและปากถูกต้อง ตาดำ เท้าแตะพื้น ไม่ลอยหรือจม กด V กลับแล้วตัวยังมองเห็นจากกล้องหลัก (มือ)
2. เดิน WASD และหมุนกล้อง ตรวจท่าทาง ABP_Unarmed ว่าสัดส่วนไม่บิด หัวโยกเบา ๆ ตามฟิสิกส์และตัวไม่ทรุด
3. เหยียดมือซ้าย/ขวา จับเครื่องมือ ขยะ และลากถัง ตรวจว่ามือถึงด้ามและจุดจับ F ถูได้ ทำความสะอาดได้ตามเดิม HUD ทำงาน

### ข้อจำกัดที่ทราบ

- ไม่มี Normal, Roughness, Metallic, AO หรือ Opacity map ในไฟล์ต้นทาง ใช้ค่าคงที่จาก material FBX เดิม (Phong → Metal/Roughness) สีตาจริงจาก Blender ไม่ทราบ จึงใช้ดำจากค่าคงที่เดิม
- `HideBoneByName` ซ่อนหัวในมุมบุคคลที่หนึ่งสำหรับทุกกล้องของ mesh นี้ (ใช้ได้ในผู้เล่นเดียว)
- แขนของตัวละครสั้น ตำแหน่งมือที่เอื้อมอยู่ต่ำในจอ IK ยืดแขนได้ถึง 1.3 เท่า
- Physics Asset มี body น้อย (ไม่มีแขนท่อนบน/ล่าง, คอ) แขนจึงห้อยด้วย body ของมือกับไหล่เท่านั้น
- ค่าสเกล 1.1, ตำแหน่งกล้อง และ Hand Collider คำนวณจาก bounds และ bone ไม่ได้ทดสอบในเกม
- การรีทาร์เก็ต Manny animation ผ่าน Compatible Skeleton ยังต้องดูในเกมว่าท่าเดินเข้ากับสัดส่วน chibi

## ถังขยะลากได้และ HUD แยกหมวด

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `b8d7bee` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่านสองรอบติดกัน (14 รายการ, 0 error) และ Save แล้ว

| Asset | การเปลี่ยนแปลง |
| --- | --- |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_GarbageBin` (ใหม่) | StaticMeshActor ทรงกระบอก placeholder (50 × 90 cm) จำลองฟิสิกส์ มวล 15 kg, Linear/Angular Damping 1/4, ล็อกการเอียงแกน X/Y (หมุนได้เฉพาะ yaw) · `HandleGrab` (Box, OverlapAllDynamic) + `HandleBar` (ภาพ, ไม่มี collision) + `GripPoint` · `CollectTrigger` (Box) เหนือปากถัง · `BeginDrag`/`EndDrag` ปิด/คืนการชน Pawn ของตัวถังระหว่างลาก · `TryCollectGarbage` เก็บเฉพาะ `BP_Garbage` ที่ไม่ได้อยู่ในมือ ขยะที่ยังถืออยู่เข้าคิว `PendingGarbage` และ timer `CheckPendingGarbage` (0.15 s) ทำงานเฉพาะตอนมีคิว เพื่อเก็บทันทีเมื่อปล่อยในช่องรับโดยไม่ต้องมี overlap ใหม่ |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_Garbage` | Mobility Movable, Simulate Physics, Generate Overlap Events, BeginPlay ตั้ง profile `PhysicsActor` จึงหยิบด้วยระบบจับเดิมได้ · `IsHeld` (มี attach parent) · dispatcher `OnDirtCompleted` · `CompleteCollection` กันซ้ำด้วย `bCollected` แจ้ง dispatcher ก่อนปิด collision/ซ่อน/Destroy |
| `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` | `TryOverlapGrab` เช็ก `BP_GarbageBin` ก่อนทางจับเดิม แล้วเรียก `TryStartBinDrag` เมื่อ Hand Collider แตะ `HandleGrab` ของมือที่เหยียดและว่าง · ใช้ `GrabHandleA` (ซ้าย)/`GrabHandleB` (ขวา) `GrabComponentAtLocation` ที่ `GripPoint` · timer `UpdateBinDrag` (`BinDragInterval` 0.033 s) ทำงานเฉพาะตอนลาก ตั้งเป้า X/Y ตาม Hand Collider และ Z ตามความสูง handle ปัจจุบัน ถังจึงไม่ถูกยก · `ReadHandIKTarget` ส่งมือที่ลากไปที่ `GripPoint` · ปล่อยเมาส์ (`SetHandExtended` false) เรียก `StopBinDrag` · ถอด E → `CollectWithHeldBag` |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_CleaningTaskManager` | นับ `BP_Stain`, `BP_Cobweb`, `BP_Garbage` แยกหมวดครั้งเดียวที่ BeginPlay ตัวแปรต่อหมวด `<Category>TotalCount`, `<Category>RemainingCount`, `<Category>RemainingPercentage` · ผูก `OnDirtCompleted` ของทั้งสามคลาส (ไม่ใช้ `OnDestroyed` แล้ว) · `HandleDirtCompleted(Dirt, Category)` กันนับซ้ำด้วย `CompletedDirt` · `CalcRemainingPercentage` = `float(Remaining) / float(max(Total, 1)) * 100` ให้ 0% เมื่อ Total = 0 · อัปเดต HUD เฉพาะเมื่อค่าเปลี่ยน ไม่มี Tick |
| `/Game/ScrubbyBoo/UI/WBP_CleaningTask` | หัวข้อ CLEANING TASKS · แถว Stains / Cobwebs / Garbage พร้อมเปอร์เซ็นต์และ ProgressBar · Cleaning Complete ซ่อนจนทุกหมวดเหลือ 0 · `SetTaskProgress(StainPercent, CobwebPercent, GarbagePercent, bComplete)` ใช้ `SetCategoryRow` ร่วมกัน ไม่มี property binding |
| `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` | ลบ actor `GarbageBag` ออกจากแผนที่ (asset `BP_GarbageBag` ยังอยู่) · วาง `GarbageBin` ที่ (-150, 250) · เพิ่ม `Garbage_4`, `Garbage_5` รวมขยะ 5 ชิ้น · stains, cobwebs, mop, broom และ `CleaningTaskManager` เดิมอยู่ครบ |

- ปุ่ม: WASD เดิน · เมาส์มอง · เมาส์ซ้าย/ขวาค้างเหยียดมือ: แตะด้ามถังเพื่อลาก, แตะขยะหรือเครื่องมือเพื่อจับ · ปล่อยปุ่มเพื่อปล่อย · F ค้างถู · V กล้องดีบัก · ไม่มีปุ่ม E แล้ว

### Checklist ทดสอบด้วยตนเอง

1. เปิด `Lvl_Test_Cleaning` ใน Standalone PIE ตรวจ HUD มุมขวาบน: Stains 100%, Cobwebs 100%, Garbage 100% และไม่มีข้อความ Cleaning Complete
2. เหยียดมือซ้ายไปที่ด้ามถัง เดินถอยและเลี้ยว ถังต้องไถตามบนพื้น ไม่ลอย ไม่หมุนคว้าง ไม่ดีดกล้องหรือตัวผู้เล่น มือซ้ายอยู่ที่ด้าม ปล่อยเมาส์ซ้ายแล้วถังหยุดอยู่ที่เดิม ทำซ้ำด้วยมือขวา
3. ลากถังด้วยมือหนึ่งแล้วใช้อีกมือหยิบขยะ ยกขยะเหนือปากถังแล้วปล่อย ขยะหายและ Garbage ลดลง 20% ต่อชิ้น ลองปล่อยขยะนอกถังหรือแค่หยิบแล้ววาง ค่า Garbage ต้องไม่เปลี่ยน
4. ลองปล่อยม็อบหรือไม้กวาดลงถัง เครื่องมือต้องไม่หาย ทำความสะอาดคราบและหยากไย่ตามเดิม Stains/Cobwebs ลดเฉพาะหมวดตัวเอง เมื่อทั้งสามหมวดเป็น 0% ต้องแสดง Cleaning Complete

### ข้อจำกัดที่ทราบ

- ถังเป็นทรงกระบอก placeholder ปิดฝา ช่องรับอยู่เหนือฝา ขยะที่ปล่อยจะถูกเก็บเมื่อแตะช่องรับเหนือถัง ยังไม่มี mesh ถังจริง
- ค่าลาก (มวล, damping, ความแข็งของ Physics Handle เดิม) เป็นค่าทดลอง ถังลากด้วยมือเดียว ถ้าจับด้ามด้วยมือที่สองจะไม่ลากซ้ำ
- ถังไม่ชน Pawn ขณะลาก เพื่อไม่ให้ดันตัวผู้เล่น จึงเดินทะลุถังได้ระหว่างลาก
- เพิ่มฟังก์ชันใหม่ด้วยพารามิเตอร์ `Actor` แล้ว cast ภายใน เพราะพารามิเตอร์ชนิดคลาส Blueprint หลุดตอน compile ทั้งโฟลเดอร์
- `BP_GarbageBag` และฟังก์ชัน `CollectWithBag`/`CollectWithHeldBag` ยังอยู่ใน asset แต่ไม่มี input เรียกแล้ว ยังไม่ลบเพราะอาจมีที่อ้างอิงอื่น

## มือมุมบุคคลที่หนึ่ง, F scrub และ Cleaning Task HUD

**IMPLEMENTED - PENDING MANUAL TEST** · 30 พฤศจิกายน 2026 · ผู้เล่นเดียว · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `ef0b61a` · ตอบประเด็น 1–3 ของรีวิว P0 ด้านล่าง

| Asset | การเปลี่ยนแปลง |
| --- | --- |
| `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` | BeginPlay ตั้ง `Owner No See` = false แล้ว `HideBoneByName(FirstPersonHiddenBone = neck_01, PBO_None)` เก็บตำแหน่งพักของ Hand Collider ทั้งสองข้าง · กล้องดีบัก V แสดงหัวกลับ (`UnHideBoneByName`) และซ่อนอีกครั้งเมื่อกลับมุมบุคคลที่หนึ่ง · F Pressed เรียก `SetHeldToolsScrubInput` เดิมแล้วเริ่ม timer `HandScrubStep` (looping) F Released หยุด timer และคืน collider ไปตำแหน่งพัก · `ReadHandIKTarget` ใช้ `bExtended OR bHandScrubActive` ให้ IK ของมือทั้งสองทำงานขณะถู |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_CleaningTool` | ถอดการสั่นมือ ±3 cm ของเครื่องมือใน `CleaningTick` และการคืนตำแหน่งใน `RestoreScrubAnchor` เพื่อไม่ให้ชนกับการถูของผู้เล่น เงื่อนไขทำความสะอาด (ถือเครื่องมือ, F, `HeadCleanZone` ทับ dirt ตรงชนิด) และ timer 0.1 วินาทีคงเดิม |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_Stain`, `BP_Cobweb` | เพิ่ม dispatcher `OnDirtCompleted(Dirt)` เรียกครั้งเดียวใน `AddCleaningProgress` เมื่อ `CleaningProgress` ถึง 100 (ฟังก์ชันเดิมออกเมื่อ ≥100 จึงไม่ยิงซ้ำ) opacity เดิมไม่เปลี่ยน |
| `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_CleaningTaskManager` (ใหม่) | BeginPlay: `GetAllActorsOfClass` หนึ่งครั้งต่อ `BP_Stain`, `BP_Cobweb`, `BP_Garbage` ผูก `OnDirtCompleted` และ `OnDestroyed` (ขยะถูกเก็บด้วยถุง) ตั้ง `TotalDirt`, `RemainingDirt` สร้าง widget · `HandleDirtCompleted` กันนับซ้ำด้วย `CompletedDirt` · `UpdateTaskUI` คำนวณ `RemainingPercentage = (float(RemainingDirt) / float(TotalDirt)) * 100` และให้ 0 เมื่อ `TotalDirt` = 0 ไม่มี Tick |
| `/Game/ScrubbyBoo/UI/WBP_CleaningTask` (ใหม่) | Border ดำโปร่ง 45% ยึดมุมขวาบน (offset 24 px, 240×104) · CLEANING TASK / Dirt Remaining หรือ Cleaning Complete / เปอร์เซ็นต์ / ProgressBar · `SetTaskProgress(RemainingPercent, bComplete)` ไม่มี property binding |
| `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` | วาง `CleaningTaskManager` หนึ่งตัว |

- ค่าปรับได้: `ScrubbyBoo|Scrub` → `HandScrubAmplitude` 6 cm, `HandScrubSpeed` 16 rad/s, `HandScrubInterval` 0.033 s และ `ScrubbyBoo|FirstPerson` → `FirstPersonHiddenBone`
- ปุ่ม: WASD เดิน · เมาส์มอง · เมาส์ซ้าย/ขวาค้างเหยียดและจับ · F ค้างถู (มือขยับเสมอ ทำความสะอาดเฉพาะเครื่องมือถูกชนิดที่แตะ dirt) · E เก็บขยะเมื่อถือถุง · V กล้องดีบัก

### Checklist ทดสอบด้วยตนเอง

1. เปิด `Lvl_Test_Cleaning` ใน Standalone PIE ตรวจว่าไม่เห็นหัว/คอบังกล้อง กดเมาส์ซ้ายและขวาทีละข้างแล้วเห็นมือแต่ละข้างเหยียด จับเครื่องมือแล้วเห็นมืออยู่ที่ด้าม
2. กด F ค้างขณะมือว่าง ถือเครื่องมือกลางอากาศ และแตะ dirt ถูกชนิด มือทั้งสองต้องขยับทันทีและหยุดคืนท่าเมื่อปล่อย F โดยของในมือยังอยู่ progress เพิ่มเฉพาะกรณีสุดท้าย
3. ใช้เครื่องมือผิดชนิดหรือถูโดยหัวไม่แตะ dirt แล้วตรวจว่าไม่สะอาด คราบยังจางตาม progress เดิม
4. HUD มุมขวาบนเริ่ม 100% ลดตามสัดส่วนเมื่อคราบ/หยากไย่ถึง 100 หรือเก็บขยะด้วย E แต่ละชิ้นลดครั้งเดียว เมื่อหมดแสดง 0% และ Cleaning Complete กด V แล้วกลับมาเพื่อตรวจว่าหัวกลับมาในกล้องดีบัก

### ข้อจำกัดที่ทราบ

- แขนที่ไม่เหยียดยังห้อยตามฟิสิกส์จึงอยู่นอกจอ มือเห็นเมื่อเหยียด จับ หรือถู ไหล่/อกอาจเข้าขอบจอเมื่อก้มต่ำหรือ spine โน้มไปข้างหน้า
- `HideBoneByName` ซ่อนหัวสำหรับทุกกล้องของ mesh นี้ ถ้าทำ multiplayer ต้องเปลี่ยนเป็นวิธีที่เห็นเฉพาะเจ้าของ
- IK ไม่ยืดกระดูก เป้ามือที่ไกลเกินช่วงแขนจะให้แขนเหยียดสุดแทน
- แต่ละแผนที่ต้องวาง `BP_CleaningTaskManager` หนึ่งตัว (ไม่ต้องกรอกจำนวน dirt) นับเฉพาะ dirt ที่มีอยู่ตอน BeginPlay และ `OnDestroyed` ของขยะนับทุกการทำลาย ไม่ใช่เฉพาะถุง
- ตัวแปร `ScrubAnchor`/`ScrubRestLocation` ใน `BP_CleaningTool` ยังอยู่แต่ไม่ขยับ collider แล้ว

## รีวิว P0 ก่อนพัฒนา Lobby และ Main Menu

30 พฤศจิกายน 2026 · ผู้เล่นเดียว · base และ revision ที่อ่านจาก worktree คือ `CleaningSystem` `ef0b61a43954dbebd27a6c090f79b1851637c02f` · WorkPlan V1 หน้า 2 และ 9 และเกณฑ์ P0 ล่าสุดจากเมษา

| ส่วนที่ตรวจ | ผลจากกราฟใน revision นี้ |
| --- | --- |
| Player, Controller และ AnimBP | `BP_PlayerFoundation` เชื่อม IA_Move/IA_MouseLook เข้ากับ Character Movement และ Controller กล้องหลักติด Capsule แยกจาก skeletal mesh ส่วนบนใช้ Physical Animation ส่วน AnimBP ใช้ Two Bone IK แยกมือซ้ายและขวา กล้องดีบัก V เปิดการมองเห็น Manny |
| Grab | เมาส์ซ้ายและขวาใช้ Hand Collider แยกกัน เก็บสถานะวัตถุและฟิสิกส์เดิมต่อมือ มีเส้นทางโอน attachment ไปมือที่ยังจับ ใช้ grip ของอุปกรณ์ และคืน collision/physics เมื่อมือสุดท้ายปล่อย ความง่ายในการจับและอาการสั่นต้องตรวจในเกม |
| Mop, Broom และ Garbage Bag | `BP_CleaningTool` ตรวจชนิดเป้าหมายและ HeadCleanZone ใช้ timer ตามสถานะถือ, F และ contact ถุงใช้ `CollectGarbage` ผ่าน E ตรวจชนิดและระยะก่อน Destroy Actor |
| Stain, Cobweb และ Garbage | คราบและหยากไย่สร้าง Dynamic Material Instance ที่ BeginPlay ใช้ progress 0–100 ปรับ opacity ตามค่า และซ่อนพร้อมปิด collision เมื่อเต็ม ฟังก์ชัน progress ออกจากงานที่เต็มแล้ว ขยะถูกทำลายผ่านการใช้ถุง ยังไม่มีเส้นทางแจ้ง UI ให้นับ completion ใน revision นี้ |

**ประเด็นที่ยืนยันบน revision นี้**

1. `BP_PlayerFoundation` ตั้ง `Owner No See` ให้ mesh หลักเมื่อใช้กล้องบุคคลที่หนึ่ง และมี skeletal mesh เพียงตัวเดียว จึงไม่มีแขนที่แสดงต่อเจ้าของผ่านกราฟนี้
2. F เรียก `SetHeldToolsScrubInput` ส่วนการเลื่อนมือเกิดใน `BP_CleaningTool` ผ่าน `CleaningTick` ที่มีเงื่อนไข dirt contact จึงขยับมือด้วย F ไม่ได้เมื่อมือว่างหรือหัวเครื่องมือไม่สัมผัส dirt ใน revision นี้
3. Asset Registry พบเฉพาะ Widget Blueprint ของ template ไม่พบ Cleaning Task UI จึงยังตรวจตำแหน่ง, การนับ BeginPlay, 100% → 0%, การกันนับซ้ำ, ระดับที่ไม่มี dirt และการอัปเดตด้วย event จากงานล่าสุดไม่ได้

**สถานะงาน** · รอ path หรือ commit ของ revision ที่มีงานล่าสุดของ Claude ก่อนแก้ Player/Cleaning ไม่มี asset ใหม่หรือแก้ในรอบนี้ MCP รายงาน `BS_UpToDate` สำหรับ Blueprint ทั้ง 11 รายการที่อ่าน ค่านี้เป็นสถานะเดิมของ asset รอบนี้ตรวจกราฟโดยไม่กด Compile และไม่รัน PIE สถานะ `IMPLEMENTED - PENDING MANUAL TEST` ของงานที่บันทึกด้านล่างเป็นของรอบก่อน Lobby และ Main Menu ยังไม่เริ่มตามลำดับ P0 → P1 → P2

**ประสิทธิภาพ** · กราฟที่ตรวจใช้ cleaning timer ตามเงื่อนไข และคราบหนึ่ง actor สร้าง DMI หนึ่งครั้ง AnimBP อัปเดต IK สองมือผ่าน Animation Update ประสิทธิภาพของ UI และผลกระทบของฟิสิกส์ระหว่างเล่นยังรอยืนยัน

### Checklist ทดสอบ P0 ใน revision ล่าสุด

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` ใน Standalone PIE ผู้เล่นเดียว ใช้ WASD และเมาส์ ตรวจว่ากล้องนิ่งขณะเดินหรือชน เห็นมือทั้งสอง และกด V เห็น Manny ทั้งตัวพร้อมฟิสิกส์ช่วงบน
2. กดเมาส์ซ้ายและขวาทีละข้างเพื่อจับคนละชิ้น แล้วลองจับชิ้นเดียวด้วยสองมือ ปล่อยมือหลักแล้วเช็กว่าอีกมือยังถืออยู่ ปล่อยมือสุดท้ายแล้วตรวจการคืนฟิสิกส์และการจัดแนว grip ของอุปกรณ์
3. กด F ค้างขณะมือว่าง ถือเครื่องมือกลางอากาศ และแตะ dirt ถูกชนิด ทั้งสามกรณีให้มือขยับและหยุดเมื่อปล่อย F โดย progress เพิ่มเฉพาะกรณีสุดท้าย ลองหัวเครื่องมือหลุดจาก dirt ใช้ผิดชนิด หรือปล่อยเครื่องมือ แล้วกลับมาถูต่อจากค่าเดิม
4. กด E เมื่อถือถุงที่ขยะ ตรวจการเก็บโดยตรง ตรวจคราบค่อย ๆ จางและหมดการชนเมื่อเสร็จ ตรวจ Cleaning Task UI มุมขวาบนจาก 100% ลงถึง 0% รวมกรณีกระตุ้นซ้ำและแผนที่ไม่มี dirt

## การจับและทำความสะอาดแบบกด F

**IMPLEMENTED - PENDING MANUAL TEST** · 27 พฤศจิกายน 2026 · ผู้เล่นเดียว

- เมษาอนุมัติให้แทนที่ Physics Grab และการเพิ่ม progress ตามความเร็วใน worktree `C:/Users/masap/GameLab-Cleaning` บน branch `CleaningSystem` ฐาน `6a4f7e049cded26412795eb940b88a1afd17f5a9` งานนี้ยังไม่มี review commit
- แก้ `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation`, `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_CleaningTool` และ `/Game/ScrubbyBoo/Blueprints/Cleaning/BP_CobwebBroom` ผ่าน Unreal MCP ผล Compile และ Save ผ่านในการแก้ gameplay ตัวอ่าน IK เดิมใช้ตำแหน่ง Hand Collider และ Grip ของมือรอง
- มือซ้ายและขวาใช้ Sphere Collider แยกกัน เปิด query overlap ระหว่างเหยียดมือว่าง ใช้รัศมีทดลอง 40 cm จุดเหยียดอยู่หน้ากล้อง 90 cm ต่ำลง 32 cm และแยกซ้ายขวาข้างละ 16 cm อุปกรณ์แนบกับมือหลักโดยอิง `GripPointA` ไม้กวาดตั้ง Pitch ของ Pivot 90° เพื่อให้หัวชี้ไปข้างหน้า
- เมื่อถือ ปิด Simulate Physics ที่ราก กัน Pawn ที่รากและปิด collision ของ mesh ลูกที่เป็นภาพ หัวทำความสะอาดใช้ `HeadCleanZone` ต่อ มือสุดท้ายคืนการจำลองและค่า collision ที่บันทึกไว้ การโอนมือหลักย้าย attachment ไปมือที่ยังจับอยู่
- หัวม็อบสัมผัส `BP_Stain` หรือหัวไม้กวาดสัมผัส `BP_Cobweb` ขณะถือเครื่องมือและกด F จึงเดิน timer ทุก 0.1 วินาที การถูสลับตำแหน่งมือ ±3 cm ตามแกนข้าง ค่าทดลอง `CleaningDuration` 4 วินาที ปรับได้ใน Blueprint Details
- `BP_Stain` และ `BP_Cobweb` เก็บ `CleaningProgress` แบบ Float 0–100 เริ่มที่ 0 และสร้าง Dynamic Material Instance ครั้งเดียว ใช้ `Opacity = 1 - CleaningProgress / 100` เมื่อครบ 100 ซ่อน dirt และปิด collision การปล่อย F การขาด contact และการปล่อยมือสุดท้ายหยุดถูโดยเก็บ progress เดิม ถุงขยะใช้ `CollectGarbage` ผ่าน E ตามเดิม
- Test level `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` · WASD เดิน · เมาส์มอง · เมาส์ซ้าย/ขวาค้างเพื่อเหยียดและจับ ปล่อยปุ่มเพื่อวาง · F ค้างเพื่อถู · E เก็บขยะเมื่อถือถุง · V ดูตัวละครจากกล้องดีบัก

- งานเก็บส่วนที่เลิกใช้ค้างเมื่อ Unreal MCP แจ้ง `Native MCP session limit reached` กราฟ input และ Tick ของ Physics Grab เดิมถูกถอดแล้ว ฟังก์ชันเดิมกับ `GrabHandleA` และ `GrabHandleB` ยังอยู่ใน asset และไม่มีเส้นทางจาก input ใหม่ กราฟวัดความเร็วหัวเครื่องมือถูกถอดแล้ว
- ผลข้างต้นเป็น Compile และ Save รอผล gameplay จากเมษา ตัวเชื่อม MCP ค้างก่อนเปิดแท็บ Blueprint สำหรับส่งมอบ

- แก้กราฟหลังใช้ Blueprint Anti-Pasta โหมด Layout (Route) บน `CleaningSystem` ฐาน `6a4f7e0` คืนการเชื่อม 28 จุดใน `BP_CleaningTool` EventGraph ผ่าน Unreal MCP รวมเส้น HeadCleanZone, timer และ progress ตรวจ 107 การเชื่อมกับกราฟก่อนจัดโหนดแล้วตรงกัน ส่วน 69 การเชื่อมที่ตรวจใน `BP_PlayerFoundation` EventGraph ตรงกันอยู่แล้ว Compile และ Save `BP_CleaningTool` ผ่าน เปิด asset ใน `Lvl_Test_Cleaning` แล้ว รอเมษาทดสอบ gameplay

### Checklist ทดสอบการจับและทำความสะอาด

1. ใช้ WASD และเมาส์ ตรวจมุมมองบุคคลที่หนึ่งและกด V ดู Manny ทั้งตัวกับการเหยียดแขนทีละข้าง
2. เข้าหาวัตถุด้วยมือซ้ายและขวาทีละข้างโดยให้ Hand Collider สัมผัส ลองถือคนละชิ้นและจับชิ้นเดียวสองมือ ปล่อยมือหลักแล้วตรวจว่าอีกมือยังถือ ปล่อยมือสุดท้ายแล้วตรวจฟิสิกส์และ collision
3. ใช้ม็อบกับคราบพื้นและไม้กวาดกับหยากไย่ กด F ค้าง ตรวจท่าถูและ opacity ที่ลดลง ทดสอบเครื่องมือผิดชนิด ด้ามแตะ dirt และสัมผัสโดยยังไม่กด F
4. ปล่อย F แยกหัวออก และปล่อยเครื่องมือทีละกรณี ตรวจว่าหยุดทันทีและกลับมาถูต่อจากค่าเดิม เมื่อครบ 100 ตรวจว่า dirt หายและ collision ปิด
5. ถือถุงขยะแล้วกด E ที่ขยะใกล้ ๆ ตรวจว่าถุงเก็บขยะผ่านการกด E และการสัมผัสอย่างเดียวไม่เก็บ

รายละเอียดต้นแบบด้านล่างเป็นประวัติ ใช้กติกาในหัวข้อนี้สำหรับการทดสอบบน `CleaningSystem`

## ส่งต่อ Player Prototype

**IMPLEMENTED - PENDING MANUAL TEST** · Single Player · `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` อยู่ใน working tree ยังไม่มี review commit

| Asset Path | หน้าที่ที่ทำแล้ว |
| --- | --- |
| `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` | WASD, mouse look, กล้องเดิม, Physics Handle สองมือ, จุดจับแยกต่อมือ, Physical Animation และกล้องดีบัก `V` |
| `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundationController` | ลงทะเบียน Enhanced Input สำหรับการเดินและมอง |
| `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundationTestGameMode` | เลือก Player pawn และ Controller ของแผนที่ทดสอบ |
| `/Game/ScrubbyBoo/Blueprints/Player/ABP_PlayerGrabIK` | Two Bone IK บน Manny ตัวหลักจากจุดจับเดิม คืนฟิสิกส์เฉพาะแขนเมื่อปล่อย |
| `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` | แผนที่ทดสอบ Player และพร็อพฟิสิกส์ |

- ค่าที่ปรับได้อยู่ใน `Class Defaults → ScrubbyBoo → Grab` (`GrabDistance`, `HoldDistance`) และ `Physical Animation` (`SpineStrength`, `ArmStrength`, `NeckStrength`, `HeadBackwardTilt`, `HeadAngularLimit`, `HeadDamping`, `MaximumForwardSpineBend` และค่าประกอบเดิม)
- ค้างยืนยันการเอื้อม การจับชิ้นเดียวกันคนละจุด การคืนฟิสิกส์ และท่าทางตอนเดิน/หมุน `HoldDistance` 170 cm อาจเกินระยะแขนเพราะ IK ไม่ยืดกระดูก มุมบุคคลที่หนึ่งยังซ่อน Manny ทั้งตัว การแสดงแขนมุมบุคคลที่หนึ่งยังค้าง
- Cleaning ต้นแบบอยู่ใน worktree `GameLab-Cleaning` ใช้ `/Game/ScrubbyBoo/Blueprints/Cleaning/` และ `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` งานร่วมที่ค้างคือ holder notification และ Interact สำหรับถุงขยะ ตาม [INTERFACES](INTERFACES.md#ส่งต่อการเชื่อมแบบผู้เล่นเดียว)

## ขอบเขตไฟล์

| ชุดไฟล์ | สิทธิ์หลังอนุมัติ |
| --- | --- |
| Player | Codex ใช้ Blueprint ใน `Content/ScrubbyBoo/Blueprints/Player/` และชุด map ทดสอบที่เมษาอนุมัติ ใช้คลาสและ API เดิมได้ตามสิทธิ์ |
| Cleaning | Claude Code ใช้ Blueprint และ asset ที่เมษาอนุมัติ ให้ตรวจโครงสร้างเดิมก่อนเสนอ path |
| สัญญาร่วม | ใช้ [INTERFACES.md](INTERFACES.md) ระบุผู้ดูแล path, inputs, outputs และ authority ก่อนสร้าง Blueprint Interface asset |
| ส่งมอบให้ทดสอบ | บันทึกผล Compile Blueprint และ checklist ใน `Docs/AI/` เมษารันการทดสอบ gameplay และยืนยันผล |

## ลำดับงาน

| ID | ผู้รับผิดชอบ | งานและที่มา | Dependency | ไฟล์ | เกณฑ์รับงาน |
| --- | --- | --- | --- | --- | --- |
| PC-01 | Codex + Claude Code ร่างร่วมกัน ผู้เขียนหนึ่งคนตามที่เมษากำหนด | ยืนยันสัญญา Player–Cleaning และวิธีประกอบ test pawn | เมษาอนุมัติ draft, เจ้าของ/ผู้เขียน, asset path, pins และ authority | สัญญาร่วม | ระบุผู้เรียกและผู้รับ, payload, server validation, lifecycle, replication condition, วิธีทดสอบแยกและ integration พร้อมบันทึกจุดที่ยังต้องตัดสินใจ |
| P-01 | Codex | Single Player Blueprint: WASD, mouse look, กล้องบุคคลที่หนึ่ง, collision, Enhanced Input, default spawn และแผนที่ทดสอบ | เมษาอนุมัติแล้ว | Blueprint สามไฟล์และ Lvl_Test_Player | ผ่านการตรวจ spawn, WASD, mouse look, กล้อง, collision และ Compile ใน Standalone PIE หนึ่งผู้เล่น |
| P-02 | Codex | Interaction: หาเป้าหมายและส่งเจตนาให้ server ตรวจ (หน้า 9) | P-01 และ PC-01 สำหรับจุดเชื่อม | Player | Host กับ Client ใช้ fixture ผ่านเส้นทางเดียวกัน เป้าหมายผิด/นอกระยะ/ถูกบังตามกติกาที่อนุมัติไม่มีผล Client แก้ state เป้าหมายเองไม่ได้ |
| P-03 | Codex | หยิบ ถือ วางและปล่อยวัตถุ น้ำหนักมีผลกับการเคลื่อนที่ตามขอบเขตที่อนุมัติ (หน้า 9) | P-02 และอนุมัติกติกา hold/weight | Player | Server เป็นผู้แก้ held state ทดสอบวางและปล่อยด้วย test props ต่างมวล ผู้เล่นสองคนขอถือเป้าหมายเดียวกันแล้วผลสอดคล้องกัน ไม่มีวัตถุติดค้างเมื่อ actor หายหรือเลิก possession ผู้เข้าใหม่เห็น held state ปัจจุบัน |
| P-04 | Codex | ต้นแบบ reaction เมื่อเอื้อม ถือ ถูกดึง ชน เซและล้ม โดยคงการเดิน/เล็งที่แม่น (หน้า 9) | P-01, P-03 และอนุมัติเงื่อนไข impact/recovery | Player | ใช้ interaction/collision fixture ให้ server ตัดสิน transition และการปล่อยของเมื่อเข้าเงื่อนไข ทดสอบ host/client และ network emulation อ้าง socket/physics asset ผ่านข้อมูลตั้งค่า |
| P-05 | Codex | ยื่นให้เพื่อนกดรับ ดึงแขน และลากผู้เล่นที่ล้ม โดยผู้ถูกดึงต้านหรือออกได้ (หน้า 9) | P-03, P-04 และอนุมัติกติกาการโอน/ดึง/ลาก | Player | ทดสอบสองผู้เล่นทั้งสองทิศทาง Server ยืนยันการรับและกันผลซ้ำ เมื่อหลุด เป้าหมายหาย หรือ disconnect การถือ/ดึงจบสอดคล้องกัน ใช้เพื่อนที่ล้มใน fixture |
| P-06 | Codex + เมษาใน Editor | สลับ Manny เป็นโมเดลจริง | P-01 และ rig/mesh/animation พร้อมส่งมอบ ทดสอบ P-02 ถึง P-05 ที่ทำแล้วซ้ำ | Player | ตั้ง mesh/skeleton, AnimBP, Physics Asset, IK, socket, offsets และ collision ตาม rig ใหม่ แล้วทดสอบกล้อง การเคลื่อนที่ interaction และ physics ที่รองรับใน Solo/PIE |
| C-01 | Claude Code | สถานะของงานบังคับและความคืบหน้า 0–100% (หน้า 2 และ 9) | เริ่มด้วย fixture ฝั่ง Cleaning ได้หลังอนุมัติ นิยามงานบังคับและวิธีนับต้องได้รับการยืนยัน | Cleaning | Server คุมงานและผลรวม คำขอซ้ำไม่เพิ่ม progress ซ้ำ เมื่อทุกงานบังคับเสร็จได้ 100% และเผยสถานะพร้อมออกให้ผู้เรียกอ่าน ทดสอบ late join ด้วยข้อมูลปัจจุบัน |
| C-02 | Claude Code | ถุงขยะเก็บ/ขนไปจุดทิ้ง ไม้กวาดกวาดหยากไย่ ม็อบถูคราบพื้นและเก็บ progress เมื่อพัก (หน้า 9) | C-01, PC-01 และยืนยันวิธีใช้/ค่าที่ยังเปิด ใช้ fixture ได้ก่อน P-02/P-03 เสร็จ | Cleaning | ทดสอบถุงขยะที่จุดทิ้ง หยากไย่มุม/ผนัง/เพดาน และพัก/ถูต่อที่คราบเดิม ตรวจว่าเครื่องมือผิดหรือเป้าหมายไม่พร้อมไม่มีผล และผู้เล่นสองคนทำงานเดียวกันแล้วผลตรงกัน |
| C-03 | Claude Code | คืนคราบเดิมเป็นงานสกปรกเมื่อมีเหตุจากระบบภายนอก (หน้า 9) | C-01, C-02 และยืนยันข้อมูล integration ก่อนเชื่อมระบบภายนอก | Cleaning | เรียกผ่าน fixture ฝั่ง server แล้วเปิดงานเดิมและอัปเดต progress หนึ่งครั้ง จำลองการเรียกซ้ำและ late join โดยไม่ต้องใช้ Ghost AI |
| QA-01 | Codex + Claude Code ในไฟล์ของตน และเมษาช่วยตั้ง Editor | ทดสอบ Player ใช้อุปกรณ์ Cleaning ผ่านสัญญาร่วม | PC-01, P-02, P-03, C-01, C-02 และ test pawn ที่ประกอบแล้ว | ทดสอบร่วม | Solo และ PIE Listen Server ≥2 ผู้เล่น สลับ host/client เป็นผู้เริ่มการกระทำ ทดสอบ invalid request, อุปกรณ์หลุดหรือถูกทำลาย, งานเป้าหมายหาย, การทำงานพร้อมกัน, late join และ latency/loss พร้อมบันทึกผลจริง |

## P-01 · Single Player Blueprint

ขอบเขตล่าสุดแทนที่แผน P-01 เดิม ทำบน `PlayerSystem` ด้วย Unreal MCP อ้าง WorkPlan หน้า 1–2 และ 9 สำหรับมุมมองบุคคลที่หนึ่งและการเดิน/เล็ง งาน multiplayer ทั้งหมดรออนุมัติแยก

| Asset | สิ่งที่ใช้งาน |
| --- | --- |
| `Content/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation.uasset` | `Character` และ Capsule เดิม กล้องติด Capsule ที่ Z=64 cm ใช้ Manny กับ `ABP_Unarmed` จาก asset เดิม กราฟ `IA_Move` ต่อ `Add Movement Input` ตาม yaw และ `IA_MouseLook` ต่อ yaw/pitch โดยตรง |
| `Content/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundationController.uasset` | ลงทะเบียน `IMC_Default` และ `IMC_MouseLook` จาก template ใน Enhanced Input Local Player Subsystem ตอนเริ่มเล่น |
| `Content/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundationTestGameMode.uasset` | ใช้ `BP_PlayerFoundation` เป็น Default Pawn Class และ `BP_PlayerFoundationController` เป็น Player Controller Class |
| `Content/ScrubbyBoo/Maps/Lvl_Test_Player.umap` | ใช้ GameMode Override เฉพาะแผนที่ มี PlayerStart, พื้น, แสง และผนังสำหรับตรวจ collision |

### ประวัติการทดสอบ P-01 ก่อนเปลี่ยน workflow

Standalone PIE หนึ่งผู้เล่นเท่านั้น ใช้ Unreal Editor 5.6.1 ผ่าน MCP ใช้ input เมาส์ใน viewport และอ่านค่ากล้องกลับผ่าน MCP หยุด PIE หลังทดสอบเสร็จ

| เกณฑ์ | ผลที่ตรวจได้ |
| --- | --- |
| Spawn | GameMode ของแผนที่สร้าง `BP_PlayerFoundation` หนึ่งตัวที่ X=240, Z≈90.15 cm หลังลงพื้น |
| WASD | ทดสอบปุ่มจริงทั้งสี่ผ่าน `key_down` และ `key_up` W ลด X, S เพิ่ม X, A เพิ่ม Y และ D ลด Y จากมุมเริ่มต้นที่ yaw 180° |
| Mouse look | เมาส์จริงใน viewport เปลี่ยน yaw จาก 180° เป็นประมาณ -166.17° และ pitch จาก 0° เป็น -5.42° |
| กล้องบุคคลที่หนึ่ง | View target คือ `BP_PlayerFoundation_C` ตำแหน่งกล้องสูงกว่า pawn 64 cm ตาม Camera Component |
| Collision | กด W ค้างจนหยุดที่ X≈54.17 cm ด้านเดิมของผนังที่ X=0 และความสูงบนพื้นคงเดิม |
| Compile | Blueprint ทั้งสาม `UpToDate` มี 0 errors และ 0 warnings |

ใช้ Blueprint และแผนที่เดิมจากรอบพัฒนา P-01 ไม่แก้ input asset, template, project config, EngineWire หรือไฟล์ C++ กราฟ Character เหลือการเชื่อม input เดินและมองโดยตรง ยังไม่มี Blueprint Interface ในงานนี้

## ต้นแบบ Player Physical Animation · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST**

- Branch `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` งานอยู่ใน working tree และยังไม่มี review commit
- ขอบเขต Single Player อ้าง WorkPlan หน้า 9 สำหรับ Player/Object Physics แก้เฉพาะ `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` โดยใช้ Manny และ `PA_Mannequin` เดิม ตั้ง `UpperBodyPhysicalAnimation` ตอน BeginPlay และจำลองตั้งแต่ `spine_02` ลงไปตามสายกระดูก รวมลำตัวส่วนบน คอ และแขน ขากับเชิงกรานขับด้วยแอนิเมชัน ส่วน Capsule และ Character Movement คุมการเคลื่อนที่
- Mesh ใช้ `Ragdoll` แบบ `PhysicsOnly` รับการชนกับฉากและข้าม `Pawn` กับพร็อพช่อง `PhysicsBody` เพื่อแยกแรงจาก Capsule และ Physics Handle กล้องยึด Capsule และซ่อนกระดูก `head` ตอนแสดง Manny ให้ผู้เล่นเห็น
- ปรับค่าก่อนเริ่มเล่นใน `Class Defaults → ScrubbyBoo → Physical Animation` ได้แก่ `PhysicalAnimationStrength` 0.75, `PhysicsBlendWeight` 0.55, `PositionStrength` 500, `OrientationStrength` 650, `Damping` 65, `MaximumLinearForce` 50000 และ `MaximumAngularForce` 100000 ค่า Damping ใช้กับ drive ทั้งเชิงเส้นและเชิงมุม
- Unreal MCP Compile ผ่านและบันทึก Blueprint แล้ว เปิด Blueprint และ `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` ค้างไว้ รอเมษาตรวจ gameplay ใน PIE ผู้เล่นเดียว

1. กด WASD เดิน หยุดกะทันหัน และเปลี่ยนทิศ มองลงดูการแกว่งของลำตัวและแขน ใช้เมาส์ตรวจการหันและความนิ่งของกล้อง
2. เดินเฉียดมุมผนังให้แขนสัมผัส ตรวจปฏิกิริยาของลำตัวและการเคลื่อนที่ของ Capsule
3. เล็งพร็อพ กดค้างและปล่อยปุ่มเมาส์ซ้ายและขวาทีละข้าง แล้วลองถือชิ้นเดียวกันด้วยสองปุ่มและปล่อยทีละปุ่มขณะเดินหรือหมุน

### กล้องดีบักบุคคลที่สาม · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ยังไม่มี review commit

- `BP_PlayerFoundation` เพิ่ม `ThirdPersonDebugCamera` บน Spring Arm ระยะ 320 cm กด `V` สลับมุมมอง กล้องเดิมทำงานตั้งแต่เริ่มเล่น การสลับไปมุมดีบักแสดงหัว Manny และซ่อนอีกครั้งเมื่อกลับมุมเดิม ระบบจับของยังเล็งจากตำแหน่งกล้องบุคคลที่หนึ่ง
- Compile ผ่านและบันทึกแล้ว ใน `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` ให้เริ่ม PIE ผู้เล่นเดียว กด `V` แล้วลองเดิน หัน และจับด้วยเมาส์ซ้ายและขวา ตรวจการขยับทั้งตัว จากนั้นกด `V` กลับมุมเดิม

### ปรับท่าทางและฟิสิกส์ของ Manny · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ยังไม่มี review commit

- แก้ `BP_PlayerFoundation` ใช้ Physical Animation Component และ `PA_Mannequin` เดิม ตั้งแรงขับและขีดจำกัดข้อต่อตอน BeginPlay ลำตัวใช้แรงคืนท่าใน world space แขนและคอใช้แรงขับตามข้อต่อแม่ หัวใช้ angular drive ของข้อต่อกับ `neck_02` เชิงกรานและขาขับด้วยแอนิเมชัน และไม่มี physics body บนกระดูกใบหน้า
- ค่าตั้งต้นใน `Class Defaults → ScrubbyBoo → Physical Animation` คือ `SpineStrength` 2.0 (ตัวคูณแรงเดิม), `ArmStrength` 12, `NeckStrength` 30, `HeadBackwardTilt` 6°, `HeadAngularLimit` 14°, `HeadDamping` 9 และ `MaximumForwardSpineBend` 24° ค่าโค้งสันหลังเป็นงบโดยประมาณ กระจายเท่ากันเป็นขีดจำกัด swing สองแกนบนสี่ข้อต่อ
- มุมบุคคลที่หนึ่งซ่อน Mesh ของผู้เล่นทั้งตัว เพราะ section ของ Manny ใช้วัสดุร่วมกันระหว่างหัวกับขา และลำตัวกับแขน กด `V` เพื่อแสดงทั้งตัวในมุมดีบัก การสลับมุมเปลี่ยนการแสดงผลของ Mesh โดยฟิสิกส์ยังทำงาน
- Unreal MCP Compile ผ่าน 0 errors และ 0 warnings บันทึกแล้ว เปิด Blueprint และ `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` ค้างไว้ รอเมษาทดสอบใน PIE ผู้เล่นเดียว

1. กด `V` ใช้ WASD เดิน หยุดเร็ว และเปลี่ยนทิศ ตรวจลำตัวตั้งตรง แขนห้อย ตลอดจนการเอียงและการตามช้าของหัว
2. ใช้เมาส์หันและกดปุ่มซ้ายหรือขวาค้างเพื่อจับพร็อพ ลองเดินหรือหมุนตอนถือ จากนั้นกด `V` กลับมุมบุคคลที่หนึ่งแล้วตรวจภาพตอนมองขึ้นและลง

### Finalize Player Prototype · จุดจับสองมือ · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** สำหรับการเก็บจุดจับแยกมือ · `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ยังไม่มี review commit

- แก้ `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` ผ่าน Unreal MCP และ Compile/Save ผ่าน `TryGrab` ส่งต่อ Hit เดิมทั้งตอนสร้างการจับใหม่และตอนใช้ Handle ร่วมกัน แต่ละมือเก็บ transform ของจุดกระทบในพิกัดของพร็อพหรือกระดูกที่โดนโดยไม่ trace เพิ่ม
- `GetLeftGrabContact` และ `GetRightGrabContact` คืน `HasContact` และ `WorldContact` เมื่อ Handle ยังจับอยู่ อย่างละจุดตามรอยเล็งของมือข้างนั้น ตำแหน่งและทิศอ้างอิงหมุนตามพร็อพ `ReleaseGrab` และ `UpdateGrabTargets` ใช้ Physics Handle เดิม และการปล่อยมือหนึ่งยังเก็บ Handle ไว้ถ้าอีกมืออ้างอิงอยู่
- ไม่มีพารามิเตอร์ใหม่ในขั้นนี้ `GrabDistance` และ `HoldDistance` ยังปรับได้ใน `Class Defaults → ScrubbyBoo → Grab` ค่าลำตัวเดิมยังอยู่ใน `Physical Animation`
- งานค้างคือเชื่อม `WorldContact` กับ Two Bone IK ของ Manny ลดน้ำหนักฟิสิกส์เฉพาะแขนที่จับ จำกัดระยะถึงตามความยาวแขน และแสดงแขนในมุมบุคคลที่หนึ่ง รออนุมัติ `/Game/ScrubbyBoo/Blueprints/Player/ABP_PlayerGrabIK` และ Mesh สำหรับแสดงผลใน `BP_PlayerFoundation` ก่อนแก้ส่วนนี้ ส่วนวัสดุ Manny เดิมรวมแขนกับลำตัว จึงยังซ่อน Mesh ทั้งตัวในมุมบุคคลที่หนึ่ง
- ทดสอบใน `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` แบบผู้เล่นเดียว เล็งคนละจุดบนพร็อพชิ้นเดียวแล้วกดเมาส์ซ้ายและขวาค้าง ตรวจค่าคืนจาก getter ของทั้งสองมือขณะหมุนพร็อพ จากนั้นปล่อยทีละปุ่มและตรวจว่ามือที่เหลือยังถืออยู่

### Manny Grab IK · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** สำหรับ IK บน Manny ตัวหลัก · `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ยังไม่มี review commit

- `/Game/ScrubbyBoo/Blueprints/Player/ABP_PlayerGrabIK` ใช้ Linked Input Pose จาก locomotion เดิม แล้วใช้ Two Bone IK แยก `hand_l` และ `hand_r` โดยปิดการยืดแขนและตั้งจุดคุมศอกแยกข้าง ตำแหน่งเป้าหมายมาจาก `GetLeftGrabContact` และ `GetRightGrabContact` อัปเดตเฉพาะมือที่จับ
- `/Game/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation` ตั้ง AnimBP นี้เป็น Post Process ของ Manny ตัวหลักใน BeginPlay `SetGrabArmPhysics` หยุดจำลองเฉพาะสายกระดูกแขนข้างที่จับและคืนค่า Physical Animation ของแขนเดิมเมื่อปล่อย ใช้ Animation Update ที่มีอยู่ตามรอบของ AnimBP และไม่เพิ่ม Character Tick
- Compile ทั้งสอง Blueprint ผ่าน 0 errors และ 0 warnings และบันทึกแล้ว ไม่ได้แก้ `ABP_Unarmed` กล้อง Movement หรือการขับ Physics Handle ค่า `GrabDistance` และ `HoldDistance` ยังปรับได้ใน `Class Defaults → ScrubbyBoo → Grab` ไม่มีพารามิเตอร์ใหม่ในรอบนี้
- ทดสอบใน `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` แบบผู้เล่นเดียว กด `V` ดู Manny แล้วลองจับทีละมือและเล็งคนละจุดบนพร็อพเดียวกัน ปล่อยทีละมือเพื่อตรวจว่าแขนคืนสู่ฟิสิกส์ `HoldDistance` เดิม 170 cm อาจเกินระยะแขน เมื่อเกิน IK จะเอื้อมเต็มช่วงโดยไม่ยืดกระดูก
- ใช้ Skeletal Mesh ตัวเดียว มุมบุคคลที่หนึ่งยังซ่อน Manny สำหรับผู้เล่นเพื่อกัน Mesh บังกล้อง จึงยังไม่เห็นแขนในมุมนี้ ส่วนวัสดุของ Mesh เดิมรวมแขนกับลำตัว ถ้าต้องแสดงเฉพาะแขนให้ใช้ Mesh แขนสำหรับแสดงผลที่ไม่มี Physics หรือ Collision และอ่านจุดจับชุดเดียวกัน

## ต้นแบบ Physics Grab สองมือ · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · รอเมษายืนยันผล gameplay

เมษาอนุมัติให้ทำด้วย Blueprint ใน `BP_PlayerFoundation` และทดสอบใน `Lvl_Test_Player` ภายใต้ PIE ผู้เล่นเดียว ขอบเขตคือเดิน มอง จับ ถือ และปล่อยวัตถุฟิสิกส์ ตามแนว gameplay ใน WorkPlan หน้า 9 การควบคุมแยกซ้าย–ขวาอ้าง Human: Fall Flat และการถือฟิสิกส์จากมุมมองบุคคลที่หนึ่งอ้าง R.E.P.O.

- Branch `PlayerSystem` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ผลอยู่ใน working tree ยังไม่มี review commit
- `Content/ScrubbyBoo/Blueprints/Player/BP_PlayerFoundation.uasset` ใช้ `IA_Move`, `IA_MouseLook`, กล้องบุคคลที่หนึ่งและ Capsule เดิม เพิ่ม event `Pressed`/`Released` สำหรับปุ่มเมาส์ทั้งสอง ใช้ Visibility trace จากกล้องและตรวจ physics simulation ก่อนจับที่จุดโดน `LeftHandHandle` และ `RightHandHandle` เก็บสถานะมือแยกกัน เมื่อจับ Component เดียวกันจะอ้าง Handle เดียวกัน `GrabComponentAtLocation` ปล่อยให้หมุนได้ และ `UpdateGrabTargets` อัปเดตตำแหน่ง Handle ที่กำลังถือ
- ค่าเริ่มต้นสำหรับต้นแบบอยู่ใน `Class Defaults → ScrubbyBoo → Grab` คือ `GrabDistance` 325 cm และ `HoldDistance` 170 cm ปรับ damping, stiffness และ interpolation ได้ที่ `GrabHandleA` และ `GrabHandleB` ซึ่งใช้ค่าเริ่มต้นของ Unreal รอบนี้ เมื่อถือคนละชิ้น จุดถือทั้งคู่เยื้องจากกึ่งกลางข้างละ 55 cm
- `Content/ScrubbyBoo/Maps/Lvl_Test_Player.umap` เพิ่ม `GrabTest_SmallCube` 8 kg, `GrabTest_MediumBox` 25 kg และ `GrabTest_LargeObject` 60 kg ใช้ `Cube` และ `BasicShapeMaterial` ของ Engine เปิด Simulate Physics และใช้โปรไฟล์ `PhysicsActor` ทั้งสามชิ้น
- ใน Editor เปิด `BP_PlayerFoundation → EventGraph` เพื่อดูปุ่มทั้งสอง ดับเบิลคลิก `TryGrab`, `ReleaseGrab` หรือ `UpdateGrabTargets` ใน My Blueprint เพื่อดูกราฟย่อย เปิด `Lvl_Test_Player` แล้ว Play แบบผู้เล่นเดียว เล็งกลางจอที่พร็อพ กดปุ่มหนึ่งค้างไว้ กดอีกปุ่มขณะยังเล็งชิ้นเดิม แล้วสลับลำดับปล่อยปุ่ม ลองเดินและหันโดยยังถืออยู่ก่อนปล่อยมือสุดท้าย

### Compile และ checklist ทดสอบด้วยตนเอง

`BP_PlayerFoundation` สถานะ `UpToDate` มี 0 errors และ 0 warnings จากการ Compile รอบ implementation บันทึก Blueprint และแผนที่แล้ว

1. เปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Player` ใน PIE ผู้เล่นเดียว ตรวจ WASD และการหันกล้องด้วยเมาส์
2. เล็งพร็อพแล้วกดค้างและปล่อยปุ่มเมาส์แต่ละข้างแยกกัน
3. เล็งชิ้นเดิมแล้วกดทั้งสองปุ่ม ปล่อยทีละปุ่ม ตรวจว่ายังถืออยู่จนปล่อยมือสุดท้าย สลับลำดับเริ่มจับและปล่อย
4. เดินและหันขณะถือ ตรวจการแกว่ง วัตถุชนผนัง และตกลงพื้นเมื่อปล่อยมือสุดท้าย

### ประวัติการตรวจจากก่อนเปลี่ยน workflow

ข้อมูลรอบก่อนเก็บไว้เป็นประวัติ ผลรับงาน gameplay รอเมษายืนยันจาก checklist ข้างต้น

| เกณฑ์ | ผลที่ตรวจได้ |
| --- | --- |
| WASD | ส่งปุ่ม W/A/S/D ผ่าน MCP และบันทึกตำแหน่ง pawn ที่เปลี่ยนตามแต่ละปุ่มขณะถือ |
| Mouse look | ส่งค่า X/Y เข้า `IA_MouseLook` แล้วอ่าน yaw/pitch ของกล้องที่เปลี่ยนจริง เช่น yaw 180° → 150° ขณะถือ การทดสอบเส้นทางเมาส์ผ่าน viewport โดยตรงหยุดเมื่อเมษากด Escape ออกจาก Computer Use |
| จับและปล่อยแยกมือ | ตรวจทั้งลำดับซ้ายก่อนบนกล่องกลางและขวาก่อนบนลูกบาศก์เล็ก ทั้งสองอ้าง Handle เดียวเมื่อจับชิ้นเดียวกัน ปล่อยมือแรกแล้วอีกมือยังถือ และปล่อยมือสุดท้ายแล้วค่าอ้างอิงทั้งสองมือกับ Component ใน Handle กลับเป็น `None` |
| เดิน หัน ฟิสิกส์ และ collision ขณะถือ | กล่องกลางแกว่งระหว่างเปลี่ยนมุมและตำแหน่ง พอเดินเข้าผนังที่ X=0 กล่องค้างด้านเดิมที่ X≈57 cm ตรวจพร็อพทั้งสามมี Simulate Physics และ `QueryAndPhysics` ใน PIE |
| ตกหลังปล่อย | กล่องกลางลดจาก Z≈133 cm ลงมาถึง Z≈60 cm ในการวัด 1.2 วินาทีหลังปล่อย และเกิดการกระทบพื้น |
| Compile | `BP_PlayerFoundation` สถานะ `UpToDate` มี 0 errors และ 0 warnings จาก Unreal MCP และบันทึก asset กับแผนที่แล้ว |

## ต้นแบบ Cleaning Tools (Mop, Cobweb Broom, Garbage Bag) · 27 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · รอเมษายืนยันผล gameplay

- Branch `CleaningSystem` ใน worktree `C:/Users/masap/GameLab-Cleaning` ฐาน `2a8f5504bb27e21e66ad13cd4b215afb19e4bbe2` ยังไม่มี review commit Editor แยกของ worktree เปิดด้วย `MCP_NATIVE_PORT=3001` ไม่ได้แตะ worktree หรือ Editor ของ Codex
- Asset ใหม่ทั้งหมดอยู่ใน `/Game/ScrubbyBoo/Blueprints/Cleaning/` (โฟลเดอร์ที่อนุมัติ) และ `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning`
  - `BP_CleaningTool` (parent StaticMeshActor, root ฟิสิกส์) มี `HeadCleanZone`, `CleanTargetClass`, `Holder`, `HeldHandCount`, `bCleaningActive` และฟังก์ชัน `NotifyGrabbed`, `NotifyReleased`, `TryCleanActor`, `CleanOverlapping`, `IsOtherToolActiveForHolder`
  - `BP_Mop` (ทำความสะอาด `BP_Stain`), `BP_CobwebBroom` (ทำความสะอาด `BP_Cobweb`), `BP_GarbageBag` (ไม่มี contact cleaning มี `CollectGarbage(Target)` และ `CollectRange` 300 cm)
  - `BP_Stain`, `BP_Cobweb`, `BP_Garbage` เป็น dirt แบบ placeholder จาก BasicShapes
  - **ชั่วคราว:** `BP_CleaningTestPawn` (ลูกของ template `BP_FirstPersonCharacter`) และ `BP_CleaningTestGameMode` ใช้ทดสอบแยกจาก Player จริงเท่านั้น
- กติกา: ทำความสะอาดเมื่อ `bCleaningActive` และ dirt เป็นคลาสที่ตรงกับอุปกรณ์ ม็อบ/ไม้กวาดทำงานด้วย overlap ของหัวเท่านั้น ด้ามไม่มีผล ถุงเก็บขยะเฉพาะเมื่อกด Interact ภายใน 300 cm ไม่เก็บด้วย overlap ผู้ถือคนเดียวมีอุปกรณ์ทำงานได้หนึ่งชิ้น สองมือบนอุปกรณ์เดียวนับ `HeldHandCount` ไม่ทำงานซ้ำ ปล่อยมือสุดท้ายแล้วหยุดทันที dirt ที่ทำความสะอาดแล้วถูกลบจากฉาก ไม่มีเวลา ความทนทาน ความจุ หรือคะแนน
- Compile ล่าสุด: 9 Blueprints ใน Cleaning folder, 0 failed, 0 flagged บันทึก asset และแผนที่แล้ว เปิด `BP_CleaningTool`, `BP_GarbageBag`, `BP_CleaningTestPawn` และ `Lvl_Test_Cleaning` ไว้ใน Editor ของ worktree
- ก่อน workflow Implementation Only มีผล ได้รันการตรวจ logic ผ่าน MCP ใน PIE ผู้เล่นเดียวแล้ว (ถือ/ไม่ถือ, เครื่องมือผิดชนิด, ปล่อยแล้ว, หนึ่งชิ้นต่อผู้ถือ, สองมือ, overlap ถุงกับขยะ, ปุ่ม G/E ของ test pawn) ผลทุกข้อตรงตามคาด ถือเป็นข้อมูลประกอบ ผล gameplay รอเมษายืนยัน

### เชื่อมกับ `BP_PlayerFoundation` · IMPLEMENTED - PENDING MANUAL TEST

- เมษาอนุมัติให้ merge `PlayerSystem` (`30c4a0a`) เข้า `CleaningSystem` ได้ merge commit `6a4f7e0` แล้ว build Editor target ของ worktree ผ่าน ส่วน integration ยังไม่ commit
- `BP_PlayerFoundation` เพิ่ม 3 ฟังก์ชัน โดยไม่แก้ `TryGrab`, `ReleaseGrab`, `UpdateGrabTargets`, กล้อง, IK หรือ body physics
  - `GetHandleCleaningTool(Handle)` คืน `BP_CleaningTool` จาก component ที่ Physics Handle จับอยู่
  - `NotifyCleaningToolHand(Handle, bGrabbed)` เรียก `NotifyGrabbed`/`NotifyReleased` บนอุปกรณ์ต่อมือหนึ่งครั้ง
  - `CollectWithBag(Bag)` trace จาก `FirstPersonCamera` ตาม `GrabDistance` โดยไม่โดนตัวเองและถุง แล้วเรียก `CollectGarbage`
- EventGraph: แจ้งหยิบหลัง `Set Left/RightGrabLocalContact` และแจ้งปล่อยก่อน `ReleaseGrab` ของเมาส์แต่ละข้าง ปุ่ม **E** (ค่าชั่วคราว) หา `BP_GarbageBag` จากมือซ้ายก่อนแล้วมือขวา ไม่มี Tick ใหม่
- `Lvl_Test_Cleaning` ใช้ GameMode Override `BP_PlayerFoundationTestGameMode` ลบ `BP_CleaningTestPawn` และ `BP_CleaningTestGameMode` ที่ไม่ใช้แล้ว (ยังอยู่ใน `e7ade44`)
- Compile: `BP_PlayerFoundation` 0 errors, 0 warnings และ Cleaning folder 7 Blueprints 0 failed บันทึกแล้ว
- ข้อจำกัด: Player cast ไปยัง `BP_CleaningTool`/`BP_GarbageBag` โดยตรงจนกว่า interface ร่วมจะได้รับอนุมัติ

### Progressive Physical Cleaning · IMPLEMENTED - PENDING MANUAL TEST

- **Dirt** (`BP_Stain`, `BP_Cobweb`): `CleaningProgress` 0–100 (ค่าเริ่มต้น 0) และ `DirtColor` สร้าง Dynamic Material Instance ครั้งเดียวตอน BeginPlay จาก `M_DirtPlaceholder` (`/Game/ScrubbyBoo/Art/Environment/`, Translucent, scalar `Opacity`, vector `DirtColor`) `AddCleaningProgress(Amount)` clamp 0–100 แล้วตั้ง Opacity = 1 − CleaningProgress/100 เฉพาะตอนค่าเปลี่ยน เมื่อถึง 100 ปิด collision และซ่อน actor ปิด `bCanEverTick`
- **Tool** (`BP_CleaningTool`): เก็บ dirt ที่ `HeadCleanZone` overlap อยู่ใน `CurrentDirt` (เพิ่มตอน BeginOverlap ลบตอน EndOverlap) `UpdateCleaningTimer` เปิด timer แบบ looping ทุก `CleaningInterval` เฉพาะเมื่อถืออยู่และมี dirt สัมผัส และหยุดเมื่อไม่ตรงเงื่อนไข `CleaningTick` วัดการเคลื่อนที่จริงของ `HeadCleanZone` ระหว่างรอบ (ม็อบวัดเฉพาะแนวพื้น XY ไม้กวาดวัด 3 แกน) เมื่อความเร็ว ≥ `MinimumCleaningSpeed` เพิ่ม progress = `CleaningRate` × เวลาที่ผ่านไปจริง progress อยู่บน dirt จึงคงไว้เมื่อหยุด ปล่อย หรือเดินออก ไม่มี Tick
- **Details** (`Cleaning|Balancing`): `CleaningDuration` 4 s, `CleaningRate` 25 /s, `CleaningInterval` 0.1 s, `MinimumCleaningSpeed` 15 cm/s, `bMeasureFloorSpeedOnly` (ม็อบ true, ไม้กวาด false) ปรับแยกใน `BP_Mop` และ `BP_CobwebBroom` ได้ เมื่อ `CleaningDuration` > 0 ตอน BeginPlay จะคำนวณ `CleaningRate` = 100 / `CleaningDuration` ค่าเริ่มต้นจึงตรงกัน (4 s → 25 /s)
- ถุงขยะยังเก็บด้วยปุ่ม E เท่านั้น สองมือ: ปล่อยมือหนึ่งยังทำความสะอาดต่อจนปล่อยมือสุดท้าย
- ระหว่างทำงาน การ compile `BP_GarbageBag` ใหม่ทำให้ input ที่ระบุชนิดเป็น `BP_GarbageBag` ใน `CollectWithBag` ของ `BP_PlayerFoundation` เสีย จึงสร้างฟังก์ชันเชื่อมทั้งสามใหม่ และให้ `CollectWithBag` รับ `Actor` แล้ว cast ภายใน ตรวจแล้วว่า compile Cleaning → Player สลับกันสองรอบผ่านทั้งหมด การ refresh Blueprint ในโฟลเดอร์ Player บันทึก `ABP_PlayerGrabIK` ใหม่ด้วย โดยไม่ได้แก้ logic
- Compile ล่าสุด: Cleaning 7 Blueprints 0 failed และ `BP_PlayerFoundation` 0 errors, 0 warnings บันทึกแล้ว `Lvl_Test_Cleaning` บันทึกแล้ว ข้อจำกัด: สีของ dirt เป็น placeholder ยังไม่มี texture จริง

### Cleaning Tool Handling (ฝั่งเครื่องมือ) · IMPLEMENTED - PENDING MANUAL TEST · ฝั่ง Player รออนุมัติ

- `BP_CleaningTool` เพิ่ม `GripPointA`, `GripPointB` (Scene Component) และ `GrabAssistCollision` (Capsule) **แก้ไขแล้ว:** เดิมตั้ง preset `UI` ให้บล็อก Visibility ทำให้ line trace ของ `TryGrab` โดน capsule ก่อน capsule เป็น query-only จึงไม่ weld กับ body ฟิสิกส์ `IsSimulatingPhysics` ของ component ที่โดนเป็น false และ `TryGrab` ปฏิเสธการจับ ตอนนี้ตั้ง capsule เป็น `NoCollision` การจับกลับเป็นเหมือนก่อนเพิ่ม capsule การเล็งง่ายขึ้นต้องรอ Sphere Trace ฝั่ง Player (ข้อ 1 ที่รออนุมัติ)
- ถือมือแรก: `ApplyHeldPhysics` เก็บ angular damping เดิมแล้วตั้ง `HeldAngularDamping` ปล่อยมือสุดท้าย: `RestoreHeldPhysics` คืนค่าเดิม Simulate Physics และ collision คงเดิม ไม่มี Tick
- ฟังก์ชันให้ Player เรียก: `GetGripLocation(NearLocation)` คืน grip ที่ใกล้จุดเล็ง และ `GetDesiredHoldRotation(ViewRotation)` คืนทิศที่ควรถือ (`OrientationMode` 1 = ม็อบ ด้ามเอียงเข้าหาผู้เล่น `HandleTiltAngle`, 2 = ไม้กวาด ด้ามชี้ตามทิศเล็ง, 0 = ถุง ห้อยตามแรงโน้มถ่วง)
- Details `Cleaning|Grip`: `HeldAngularDamping` 8, `RotationStrength` 1500, `GrabAssistRadius` 40, `OrientationMode`, `HandleTiltAngle` 15 ตำแหน่ง grip: ม็อบ 10 และ 50 cm ใต้ปลายด้าม, ไม้กวาด 20 และ 70 cm จากปลายด้าม, ถุง ด้านบนใกล้ปากถุง
- **รออนุมัติแก้ `BP_PlayerFoundation`:** (1) `TryGrab` ใช้ Sphere Trace สำรองเมื่อ line trace พลาด และรับเฉพาะ `BP_CleaningTool` (2) เมื่อจับเครื่องมือ ให้จับที่ `GetGripLocation` และถ้า `bUseAssist` ใช้ `GrabComponentAtLocationWithRotation` กับตั้ง Angular Stiffness ของ handle เป็น `RotationStrength` (3) `UpdateGrabTargets` เดิมตั้ง target rotation จาก `GetDesiredHoldRotation` เฉพาะ handle ที่ถือเครื่องมือ สองมือใช้ handle เดียวกันจึงมี rotation drive เดียว (4) ปล่อยมือสุดท้ายคืนค่า stiffness เดิมของ handle ของทั่วไปยังจับแบบเดิม
- Compile: Cleaning 7 Blueprints 0 failed, `BP_PlayerFoundation` compile ซ้ำผ่าน (ไม่ได้แก้)

### ปุ่มควบคุมใน `Lvl_Test_Cleaning`

WASD/เมาส์ตาม Player · **เมาส์ซ้าย/ขวา** กดค้างเพื่อจับด้วยมือซ้าย/ขวา ปล่อยปุ่มเพื่อวาง · **E** Interact เก็บขยะเมื่อถือถุง (ค่าชั่วคราว) · **V** กล้อง debug ของ Player

### Checklist ทดสอบด้วยตนเอง

1. จับม็อบแล้วลากหัวม็อบผ่านคราบ คราบหายไป ด้ามแตะคราบแล้วไม่หาย
2. จับไม้กวาด เงยหน้าให้หัวไม้กวาดแตะหยากไย่ที่ผนังและเพดาน หยากไย่หายไป
3. จับถุง เล็งขยะใกล้ ๆ กด E ขยะหายไป เอาถุงไปชนขยะเฉย ๆ ไม่เก็บ
4. ใช้อุปกรณ์ผิดชนิด ไม่มีผล ปล่อยอุปกรณ์ให้ตกใส่ dirt ไม่มีผล
5. จับชิ้นเดิมสองมือ ปล่อยมือหนึ่งยังทำงาน ปล่อยมือสุดท้ายหยุดทำงาน จับอุปกรณ์อีกชิ้นด้วยมืออีกข้าง ชิ้นที่สองไม่ทำงาน

## ผลรีวิวสถาปัตยกรรมโดย Claude Code · รอเมษาตัดสิน

บันทึกประวัติการรีวิวแผนเดิม ข้อเสนอในส่วนนี้ไม่ใช่ขอบเขต P-01 Single Player และต้องขออนุมัติแยกก่อนนำไปใช้

รีวิว 27 พฤศจิกายน 2026 บน `PlayerSystem` `2a8f550` (working tree ยังไม่ commit) เทียบซอร์สจริง, WorkPlan V1 หน้า 9–11, Technical Architecture v0.1, FigJam Architecture v0.1 และแผน P-01/สัญญาร่วมฉบับล่าสุด ยังไม่ได้ build หรือเปิด Editor ข้อเสนอด้านล่างต้องให้เมษาอนุมัติก่อนนำไปแก้ task

| ID | ข้อค้นพบ | ข้อเสนอให้แก้ก่อนลงมือ |
| --- | --- | --- |
| R-01 · วิกฤต | สัญญาร่วมห้าม include/cast ข้าม feature แต่ยังไม่มีที่วาง declaration ที่ใช้ร่วมกันได้นอก `Shared/` จึงยังเชื่อม Player กับ Cleaning ด้วย C++ ไม่ได้ | ขออนุมัติเจ้าของ `Shared/` สำหรับ interface + struct บริบทหนึ่งชุด กำหนดผู้เขียนคนเดียวใน PC-01 |
| R-02 · วิกฤต | `CanApplyCleaningInteraction`/`ApplyCleaningInteraction` ทำให้ Player ต้องรู้จัก Cleaning และ `ResolveInteractionContext` เป็นขั้นตอนภายใน Player ไม่ใช่สัญญา | ใช้ interface กลางแบบเดียวกับ `UInteractableInterface` ใน Technical Architecture ให้เป้าหมาย/อุปกรณ์ Cleaning implement เอง Player ส่งเพียงบริบทที่ server ตรวจแล้ว (instigator, held actor, hit component, hit location) |
| R-03 · วิกฤต | สัญญามีแค่การกระทำครั้งเดียว แต่การถูคราบและกวาดหยากไย่เป็นงานต่อเนื่อง ม็อบต้องเก็บ progress เมื่อพัก (หน้า 9) และการสวดคุมระยะพักการถูได้ (หน้า 11) | เพิ่มคู่ BeginUse/EndUse ที่ส่งผ่าน `Server_` RPC ให้ server สะสม progress ตามเวลา ห้ามส่ง RPC ทุกเฟรม และให้ระบบภายนอกสั่งพักการใช้งานได้ |
| R-04 · วิกฤตสำหรับ P-03 | ยังไม่ได้เลือก network model ของการถือ Physics Handle ไม่ replicate เอง ถ้าจำลองบน server อย่างเดียว ผู้ถือฝั่ง client จะเห็นของหน่วง | ระบุใน P-03 ว่า server จำลองของที่ถือแล้ว replicate movement ส่วนผู้ถือทำ smoothing/prediction เฉพาะภาพ หรือเลือกโหมด physics replication ของ UE 5.6 ที่ต้องเปิดใน Config (ต้องขอเจ้าของ Config) |
| R-05 | ยังไม่มีทางให้ระบบอื่นบังคับปล่อยของ แต่ WorkPlan ให้ชน/ล้มแล้วของหลุดมือ (หน้า 9) และให้ผีทำม็อบหลุดหรือแย่งอุปกรณ์ไปตกใกล้เท้า (หน้า 10) | เพิ่ม API ฝั่ง server สำหรับ force release พร้อมเหตุผลและจุดตก ใน component การถือ |
| R-06 | ระยะ trace ของ Interaction ถูกกำหนดตายตัวที่ฝั่ง Player แต่ไม้กวาดต้องเอื้อมถึงเพดาน (หน้า 9) และอัปเกรดทำให้ด้ามยาวขึ้น/หัวม็อบกว้างขึ้น (หน้า 11) | ให้อุปกรณ์ที่ถืออยู่ส่งค่าระยะเอื้อมผ่าน interface และให้ server ใช้ค่าเดียวกันตอนตรวจ |
| R-07 | หลายระบบจะแก้ความเร็วเดินพร้อมกัน ทั้งน้ำหนักของที่ถือ คนลากเดินช้าลง วิ่ง และผียื้อ (หน้า 9–10) ถ้าเปลี่ยน `MaxWalkSpeed` ฝั่ง server อย่างเดียวจะเกิด correction | ให้ Player รวม speed modifier จุดเดียว คำนวณจาก state ที่ replicate แล้วทั้งสองฝั่ง ออกแบบใน P-01 หรือ P-03 |
| R-08 | P-04 ยังไม่ระบุ network model ของ ragdoll และ Technical Architecture ยังไม่ได้ทดสอบว่า ragdoll replicate ได้ | replicate เฉพาะ physics state กับเหตุแรงกระแทก ให้แต่ละเครื่องจำลอง ragdoll เป็นภาพ capsule ยังเป็นตำแหน่งจริงของ server และใช้ physical animation ระหว่างเอื้อม/ถือเป็นภาพเฉพาะเครื่อง |
| R-09 | ชื่อในแผน P-01 (`AScrubbyPlayerCharacter`, `BP_PlayerFoundation`) ต่างจาก `AScrubbyCharacter` ใน Multiplayer Architecture และ `BP_ScrubbyCharacter` ใน Team Workflow ถ้าเปลี่ยนชื่อภายหลังต้องเพิ่ม CoreRedirects ใน `Config/` | ให้เมษาเลือกชื่อถาวรก่อน P-01 ไม่ใช้ชื่อตามเฟส เช่น Foundation กับ pawn ที่จะใช้ต่อ |
| R-10 | ชื่อและที่อยู่ของการถือยังไม่ตรงกัน Technical Architecture ใช้ `UPlayerHoldComponent` ส่วน Multiplayer Architecture ใช้ `UGrabComponent` และ Team Workflow ใช้ `Systems/Grab/` | ใช้ชื่อเดียวใน `Systems/Grab/` และยืนยันกับเมษาก่อน P-03 |
| R-11 | `GetCleaningState` ระบุ Player เป็นผู้อ่าน แต่ Player ไม่ต้องใช้ ผู้อ่านจริงคือเงื่อนไขออกด่านและ UI ในอนาคต | ตัด Player ออกจากผู้อ่าน ให้เก็บความคืบหน้ารวมบน replicated actor ของ Cleaning ที่ relevant กับทุกคน เลี่ยงการแก้ GameState ใน `Core/` |
| R-12 | INTERFACES ใช้แจ้ง `OnHeldActorChanged` ผ่าน delegate ของ Player ซึ่งทำให้ Cleaning ต้อง bind ข้าม feature | แจ้งของที่ถูกถือผ่าน interface บน held actor เอง (picked up/dropped) อุปกรณ์ Cleaning จึงรับรู้ได้โดยไม่ต้องรู้จัก Player |

ลำดับที่เสนอ: P-01 → PC-01 (header draft จริง + อนุมัติ `Shared/`) → P-02 → P-03 → C-01/C-02 ด้วย fixture → QA-01 → P-04 → P-05 → P-06 ให้ Cleaning ทดสอบร่วมได้ก่อนถึงงาน physics ของร่างกายที่ยังมีค่าเปิดอยู่มาก

Input assets ที่ยังขาด: Interact/หยิบ, ปล่อย, ใช้อุปกรณ์ และวิ่ง ส่วน template มีเพียง Move/Look/MouseLook/Jump ต้องเลือกปุ่มจริงและที่เก็บ asset เพราะ `Content/ScrubbyBoo/` ยังไม่มีโฟลเดอร์ Input

## ขอบเขตที่รอข้อสรุป

- การเลือกปุ่มจริง ค่าแรง/มวล/ระยะ ค่า recovery การยกสองคน การคืนอุปกรณ์ที่เอื้อมไม่ถึง และการใช้เศษจากของแตกเป็นงานเพิ่ม มีรายละเอียดที่ต้องตกลงตาม WorkPlan หน้า 9
- UI, death/revival, เศรษฐกิจ, combat/upgrade/ตราขับผี, Ghost AI, Voice Interaction, ระบบ Lobby/Steam และเงื่อนไขออกด่านฝั่ง GameMode อยู่นอก backlog ปัจจุบัน

## ข้อมูลส่งมอบต่อ task

- ID, ผู้รับผิดชอบ, branch, base commit และ review commit/diff
- ไฟล์ที่อนุญาตและไฟล์ที่เปลี่ยนจริง
- ฟีเจอร์ที่ทำ ผล Compile และสถานะ `IMPLEMENTED - PENDING MANUAL TEST` จนกว่าเมษาจะยืนยันผล gameplay
- Test level path, ปุ่มควบคุม, checklist ทดสอบด้วยตนเองแบบสั้น และข้อจำกัดที่ทราบ

## MainCha2 · แก้การเสียรูปใน Player Blueprint · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · `PlayerSystem` ฐาน `f2eaf8c` · UE 5.6.1 · ยังไม่มี review commit

- การประเมิน pose ใน Editor พบว่า Manny `MM_Idle` ย้าย pelvis ของ MainCha2 จาก Z 57.009 ไป 93.790 cm และ head จาก 96.817 ไป 155.172 cm เมื่อใช้ reference pose ผ่าน Player layer ตำแหน่งกระดูกที่ตรวจตรงกับ rig ใหม่
- `BP_PlayerFoundation` ใช้ `MainCha2` กับ skeleton และ Physics Asset ของตัวเอง และตั้ง `ABP_PlayerGrabIK` เป็น Anim Class โดยตรง ถอดการรันเป็น Post Process ซ้ำ ใส่ guard ให้เริ่มอัปเดต gameplay หลัง BeginPlay ตั้งค่าตัวละครและ morph ปากแล้ว
- MainCha1 สูง 150.733 cm ใน reference pose และ 165.806 cm ที่ scale 1.10 · MainCha2 สูง 150.881 cm · ตั้ง uniform scale 1.098915 ให้สูง 165.806 cm · Location (0,0,-86.774), Rotation (Pitch 0°, Yaw -90°, Roll 0°) · Capsule half height 88 cm
- `ABP_PlayerGrabIK` ตั้ง upperarm Y (Pitch) +14.75° และ Z (Yaw) +74.25° แยกซ้าย/ขวาใน Class Defaults หมวด MainCha2 Arm Reach โดยใช้ bone-local additive และ Roll 0° · มุมอ้างอิงประมาณ 20° ออกด้านข้าง · Collider ตามมือเมื่อเอื้อม และแยก blend ไป IK เมื่อจับ ลาก หรือถู
- กราฟ Physical Animation ข้าม body/constraint ชื่อเดิมที่ไม่มีใน Physics Asset ใหม่ ตั้ง head drive ให้ใช้ตำแหน่งเป็นกลางตาม constraint และลด shoulder twist limit เป็น 20° ส่วน geometry และ self-collision ของ Physics Asset ยังใช้ค่าที่นำเข้า
- `Body_004` เปิด Used with Morph Targets และ recompile · พบ morph ปากครบ 5 ชื่อ · `BP_PlayerFoundation` และ `ABP_PlayerGrabIK` Compile ผ่าน 0 errors / 0 warnings
- ทดสอบด้วยตนเองที่ `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` · กด V ดูสัดส่วน ตาและปาก · เดินและย่อด้วย Ctrl · กดเมาส์ทีละข้างแล้วจับสองมือ · กด F ถูและลองลากถังพร้อมถือของ · ฐาน pose ปัจจุบันไม่เล่นคลิป locomotion ของ Manny จึงต้องตรวจภาพการเดินและการเข้าถึง Grip จริงในเกม

### MainCha2 · ท่าเดินขา

**IMPLEMENTED - PENDING MANUAL TEST** · `PlayerSystem` · `ABP_PlayerGrabIK` Compile และ Save ผ่าน 0 errors / 0 warnings

- เพิ่มการแกว่งต้นขาและพับเข่าสลับข้างแบบ additive จาก reference pose ของ MainCha2 ใช้ความเร็วและทิศการเดินจริง พร้อม blend ตอนเริ่มและหยุด ใช้ Anim Blueprint update เดิม
- เมื่อย่อ ท่าเดินค่อย ๆ ลดน้ำหนักเพื่อให้ IK ขาเดิมรับช่วง · ทดสอบเดินหน้า ถอย และเดินด้านข้างด้วยมุมกล้อง V ใน `Lvl_Test_Cleaning`

### MainCha2 · เพิ่มแรงเฉื่อยให้ขา

**IMPLEMENTED - PENDING MANUAL TEST** · `PlayerSystem` · `ABP_PlayerGrabIK` Compile และ Save ผ่าน 0 errors / 0 warnings

- ใช้ `Vector Spring Interp` แยกซ้ายและขวาให้ต้นขากับเข่าตามท่าเดินแบบมีแรงหน่วง และเพิ่มการแกว่งจากแรงเฉื่อยเมื่อออกตัว เบรก หรือเปลี่ยนทิศ ใช้ Anim Blueprint update เดิมและไม่มี body collision เพิ่ม
- ค่าเริ่มต้น `LegSwingStiffness` 155, `LegSwingDamping` 0.43 ในหมวด `ScrubbyBoo|MainCha2 Walk` · ใช้กล้อง V ตรวจการแกว่งและการหยุดใน `Lvl_Test_Cleaning`
