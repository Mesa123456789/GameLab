# สถานะงาน AI

อัปเดต 1 ธันวาคม 2026 · คืน Physical Animation แบบ floppy และ locomotion ของ MainCha2 บน `PlayerSystem` · **IMPLEMENTED - PENDING MANUAL TEST**
อัปเดต 14 ธันวาคม 2026 · ปรับภาพลักษณ์ UI บน `UI` · **IMPLEMENTED - PENDING MANUAL TEST**
อัปเดต 17 ธันวาคม 2026 · ปรับปุ่มควบคุม (F จับ, Q ปล่อย, LMB ใช้อุปกรณ์, RMB ซูม, V ไมค์, R สกิล, F8 กล้อง debug) บน `PlayerSystem` หลัง merge `origin/main` (5abd6d0) · **IMPLEMENTED - PENDING MANUAL TEST**
อัปเดต 17 ธันวาคม 2026 · ปรับรอบสุดท้าย: V กดค้างพูด, Q แตะปล่อย/ค้างแล้วปล่อยเพื่อขว้าง, จับมือเดียวต่อชิ้น, ซูม 1.7 เท่า, ไม้ถูพื้นยกตามกล้องเมื่อมองขึ้น บน `PlayerSystem` (ฐาน 8bbc71c) · **IMPLEMENTED - PENDING MANUAL TEST**

| ผู้รับผิดชอบ | งาน | สถานะ |
| --- | --- | --- |
| Codex | จับด้วย Hand Collider และเชื่อมการทำความสะอาดแบบกด F | เปลี่ยนเส้นทาง gameplay ใน `BP_PlayerFoundation` และ `BP_CleaningTool` แล้ว รอเมษาทดสอบ |
| Claude Code | Cleaning Tools, Targets และ Progress | ใช้ Blueprint เครื่องมือและเป้าหมายเดิมใน `CleaningSystem` |
| โชต | การพัฒนา C++ และระบบในความรับผิดชอบของโชต | ขอบเขตเจ้าของเดิม |
| เมษา | ทดสอบ gameplay | ใช้ `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` |
| Claude Code | ปรับภาพลักษณ์ UI ใน `WBP_*` เดิม | รอเมษาทดสอบบน `UI` |

## Customize · ตัวละครใหม่และหน้า Customize · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · branch `Customize` (แตกจาก `UI` ที่ `6066de5`) · ยังไม่ commit และไม่ push · `WBP_Locker`, `WBP_Settings`, `BP_CustomizePreview`, `BFL_Customize`, `AC_CustomizeAppearance`, `BP_PlayerFoundation` Compile 0 error 0 warning และ Save แล้ว · ไม่รัน PIE

- รอบ 2 (คำสั่งเมษา 15 ธ.ค. 14:57 น.): ใช้ `MainCha__2_` ที่เมษา import และตั้งใน `BP_PlayerFoundation` แล้วเป็นทั้งตัวละครที่เล่นและตัวพรีวิว ไม่แตะ Skeleton, Physics Asset, ABP, scale หรือ graph ของ Player
- เพิ่มหมวด Body, แก้สีรีเซ็ตเมื่อเปลี่ยนหมวด, ใช้ไอคอนหมวดของเมษา, Settings ย้าย Reset Default ไปมุมขวาล่าง และสีที่ Save ส่งไปตัวละครที่เล่นด้วย `AC_CustomizeAppearance`
- `MainCha3` (Static Mesh รอบแรก) ไม่ได้ใช้แล้ว ยังไม่ลบ รอเมษาตัดสิน
- [วิธีทดสอบ](TASKS.md#customize--ตัวละครใหม่และหน้า-customize--15-ธันวาคม-2026)

## UI · หน้า Play / Host & Join ตามแบบอ้างอิง · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · branch `UI` · ยังไม่ commit และไม่ push · `WBP_MainMenu` และ `WBP_RoomRow` (ใหม่) Compile 0 error และ Save แล้ว · ไม่รัน PIE · [วิธีทดสอบ](TASKS.md#ui--หน้า-play--host--join-ตามแบบอ้างอิง--15-ธันวาคม-2026)

## UI · แท็บ Settings ค้างสถานะและแถบ slider · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · branch `UI` · ยังไม่ commit และไม่ push · `WBP_Settings`, `WBP_MainMenu` และ `WBP_JobBoard` Compile 0 error และ Save แล้ว · ไม่รัน PIE · [วิธีทดสอบ](TASKS.md#ui--แท็บ-settings-ค้างสถานะและแถบ-slider--15-ธันวาคม-2026)

## UI · ปุ่มเลือกด่านใน Job Board · 15 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · branch `UI` · ยังไม่ commit และไม่ push · `WBP_JobEntry` และ `WBP_JobBoard` Compile 0 error และ Save แล้ว · ไม่รัน PIE · [วิธีทดสอบ](TASKS.md#ui--ปุ่มเลือกด่านใน-job-board--15-ธันวาคม-2026)

## UI · ปรับภาพลักษณ์ตามแบบอ้างอิง · 14 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · branch `UI` ฐาน `0168373` (fast-forward จาก `2a8f550`) · commit asset ที่ import `a896ade` · งานปรับ widget ยังไม่ commit และยังไม่ push · Compile 48 Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (0 failed) ผ่าน Unreal MCP พอร์ต 3000 · ไม่รัน PIE

- ปรับ 13 widget ใน `/Game/ScrubbyBoo/UI/` เฉพาะ Designer ส่วน `WBP_LobbyHUD` มีเพียง `WBP_Crosshair` จึงได้รูปแบบใหม่ผ่าน widget นั้น Event Graph ทั้ง 14 widget ตรงกับก่อนแก้ widget เดิมครบทุกตัว widget ตกแต่งที่เพิ่มใช้ชื่อขึ้นต้น `Deco_`
- ใช้ Baloo 2 กับข้อความอังกฤษ และคง `Font_ScrubbyBoo_Multilingual` กับคำร่าย ช่องชื่อห้อง ภาษา และอุปกรณ์ไมค์ เพราะ Baloo 2 ไม่มีอักษรไทยและญี่ปุ่น
- **รอบที่สอง (แก้ให้ตรงแบบอ้างอิง):** `WBP_MainMenu` มีหน้า Main Menu (Play, Settings, Exit) และหน้า Host/Join ใน `Switcher_Pages` ส่วน `WBP_MatchHUD` จัดตำแหน่งใหม่ เพิ่มไมค์ เปอร์เซ็นต์ราย Stain/Cobweb/Garbage และไอคอนกับแถบงานที่กำลังทำ เพิ่ม graph เฉพาะ UI ที่ขับด้วย event ไม่มี Tick, timer หรือ binding ต่อเฟรม graph เดิมอยู่ครบ ยกเว้นสองเส้นใน `UpdateCleaning` ที่แก้หน่วย 0–100 เป็น 0–1 และปัดเปอร์เซ็นต์ลง Compile 47 Blueprint ไม่พบ error ไม่รัน PIE ยังไม่ commit และไม่ push
- [วิธีทดสอบและข้อจำกัด](TASKS.md#ui--ปรับภาพลักษณ์ตามแบบอ้างอิง--14-ธันวาคม-2026)

## MainCha2 · คืน Physical Animation แบบ floppy เดิม · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `PlayerSystem` ฐาน `f2eaf8c` · แก้ retargeting ของ `MainCha2_Skeleton`, `BP_PlayerFoundation` และ `ABP_PlayerGrabIK` · Compile 20 Blueprint ผ่าน 0 failed · ไม่รัน PIE · [รายละเอียด](TASKS.md#maincha2--คืน-physical-animation-แบบ-floppy-เดิม--1-ธันวาคม-2026)

## PlayerSystem · เปลี่ยนตัวละคร MainCha รุ่น rig ใหม่ · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `PlayerSystem` ฐาน `f2eaf8c` · import `MainCha2`, `MainCha2_Skeleton` และ `MainCha2_PhysicsAsset` จาก `MainCha_UE-20261201T081912-89be.fbx` · แก้ `BP_PlayerFoundation` และ `ABP_PlayerGrabIK` · Compile Blueprint 20 รายการใต้ `/Game/ScrubbyBoo` ผ่าน (0 failed) และ lint สอง asset ที่แก้ไม่พบปัญหา ผ่าน Unreal MCP พอร์ต 3000 · ไม่รัน PIE · เก็บ asset รุ่นเดิมไว้ · [วิธีทดสอบ](TASKS.md#playersystem--เปลี่ยนตัวละคร-maincha-รุ่น-rig-ใหม่-ตาสปริง-และปากพร้อมใช้--1-ธันวาคม-2026)

## PlayerSystem · ซ่อนตัวใน FPS, ถือของแบบอิงกล้อง และ Interaction Crosshair · 1 ธันวาคม 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code รับช่วงจาก Codex · `PlayerSystem` ฐาน `282961c` · Compile และ Save ผ่าน `BP_PlayerFoundation`, `ABP_PlayerGrabIK`, `BPI_HeldItemPresentation` และ `WBP_InteractionCrosshair` (0 error, 0 warning, lint ไม่พบปัญหา) ผ่าน Unreal MCP พอร์ต 3000 · ลบ `ABP_MainChaFirstPersonView` ที่ไม่มีการอ้างอิง · ไม่รัน PIE · [วิธีทดสอบ](TASKS.md#playersystem--ซ่อนตัวใน-fps-ถือของแบบอิงกล้อง-และ-interaction-crosshair--1-ธันวาคม-2026)

## MainCha · การแสดงแขนในมุมบุคคลที่หนึ่ง

**IMPLEMENTED - PENDING MANUAL TEST** · Codex · `CleaningSystem` ฐาน `5d48715` · Compile และ Save ผ่าน `BP_PlayerFoundation`, `ABP_PlayerGrabIK` และ `ABP_MainChaFirstPersonView` ผ่าน Unreal MCP พอร์ต 3001 · [วิธีทดสอบ](TASKS.md#maincha--การแสดงแขนในมุมบุคคลที่หนึ่ง)

## MainCha · ฟิสิกส์แขนและกดค้างเพื่อย่อ · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Codex · `CleaningSystem` ฐาน `401abff` · `BP_PlayerFoundation` และ `ABP_PlayerGrabIK` Compile และ Save ผ่านบน UE 5.6.1 ผ่าน Unreal MCP พอร์ต 3001 · เปิด `Lvl_Test_Cleaning` สำหรับเมษาทดสอบ

- ให้ AnimBP คุมการสลับฟิสิกส์แขนทางเดียว และคืนฟิสิกส์เมื่อ IK alpha ลงถึง 0.02 เพิ่มช่วง Swing2 ของไหล่จาก 62° เป็น 100° ตอนเริ่มเกมเพื่อให้แขนลงจาก T-pose ได้ คงข้อจำกัดแกนอื่นและ Physics Asset เดิม
- กด Left Ctrl ค้างเพื่อย่อด้วย Character Movement ปรับ Capsule, กล้อง และท่าจริงของ MainCha โดยลด pelvis และใช้ Two Bone IK ของขาทั้งสอง ดูค่าและ checklist ใน [TASKS](TASKS.md#maincha--ฟิสิกส์แขนและกดค้างเพื่อย่อ)

## ตัวละครเวอร์ชันใหม่และการเหยียดแขนเฉียงข้าง · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `CleaningSystem` ฐาน `5b9be94` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (14 รายการ, 0 error) ไม่รัน PIE · ตัวละครอยู่ที่ `/Game/ScrubbyBoo/Art/Characters/MainCha/` (โฟลเดอร์ `Main_Cha` เดิมถูกลบใน Editor) · รายละเอียดใน [TASKS](TASKS.md#ตัวละครเวอร์ชันใหม่และการเหยียดแขนเฉียงข้าง)

## การเหยียดแขนเต็มของ MainCha · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · `CleaningSystem` ฐาน `f448ade` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (14 รายการ, 0 error) ไม่รัน PIE · รายละเอียดใน [TASKS](TASKS.md#การเหยียดแขนเต็มของ-maincha)

## ตัวละครหลัก MainCha · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `06f74a3` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (14 รายการ, 0 error) และ Save ผ่าน Unreal MCP port 3001 ไม่รัน PIE

- `BP_PlayerFoundation` ใช้ `/Game/ScrubbyBoo/Art/Characters/Main_Cha/MainCha1` (asset ที่ import ยังไม่เคย save ลงดิสก์ จึง save และ commit รอบนี้) สเกล 1.1, Z -84, Yaw -90 · capsule เดิม (half height 88, radius 34)
- หัวหาย: กราฟกล้อง V ที่ Claude เพิ่มรอบก่อนต่อสลับกัน (ซ่อนหัวตอนเข้ากล้องดีบัก, แสดงหัวและซ่อนทั้งตัวตอนกลับมุมบุคคลที่หนึ่ง) แก้แล้ว
- วัสดุ: texture ฝังใน FBX ถูกแตกเป็นไฟล์ `MainCha.fbm` ไม่มีนามสกุล Unreal จึงไม่ได้ import และวัสดุใช้ DefaultTexture
- รายละเอียดอยู่ใน [TASKS](TASKS.md#ตัวละครหลัก-maincha)

## ถังขยะลากได้และ HUD แยกหมวด · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `b8d7bee` · Compile ทุก Blueprint ใต้ `/Game/ScrubbyBoo` ผ่าน (14 รายการ, 0 error) และ Save ผ่าน Unreal MCP port 3001 ไม่รัน PIE

- ถุงขยะและปุ่ม E ถูกถอดจากการเล่น ใช้ `BP_GarbageBin` ลากด้วยมือซ้ายหรือขวาผ่าน Physics Handle เดิม (`GrabHandleA`/`GrabHandleB`) ขยะ `BP_Garbage` หยิบได้ด้วยระบบจับเดิมและเก็บเมื่อปล่อยลงช่องรับของถัง
- HUD แสดง Stains, Cobwebs, Garbage แยกกัน และแสดง Cleaning Complete เมื่อทั้งสามหมวดเหลือ 0
- รายละเอียด asset, ปุ่ม, checklist และข้อจำกัดอยู่ใน [TASKS](TASKS.md#ถังขยะลากได้และ-hud-แยกหมวด)

## มือมุมบุคคลที่หนึ่ง, F scrub และ Cleaning Task HUD · 30 พฤศจิกายน 2026

**IMPLEMENTED - PENDING MANUAL TEST** · Claude Code · worktree `C:/Users/masap/GameLab-Cleaning` · `CleaningSystem` ฐาน `ef0b61a` · Compile และ Save ผ่านทุก asset ผ่าน Unreal MCP port 3001 ไม่รัน PIE

- มือ: Manny ตัวหลักแสดงให้เจ้าของเห็นแล้ว ซ่อนเฉพาะ `neck_01` (คอและหัว) ในมุมบุคคลที่หนึ่ง ฟิสิกส์ช่วงบน กล้อง และการเดินเดิมไม่เปลี่ยน ไม่มี mesh แขนแยก
- F: ขยับมือทั้งสองเป็นวงรีด้วย timer 0.033 วินาทีเฉพาะตอนกดค้าง ไม่ต้องถือของหรือแตะ dirt เครื่องมือที่ถือตามมือไป การทำความสะอาดจริงยังใช้เงื่อนไขเดิมใน `BP_CleaningTool`
- HUD: `WBP_CleaningTask` มุมขวาบน นับ dirt ครั้งเดียวที่ BeginPlay ผ่าน `BP_CleaningTaskManager` และอัปเดตเมื่อ dirt เสร็จผ่าน dispatcher เท่านั้น
- รายละเอียด asset, ปุ่ม, checklist และข้อจำกัดอยู่ใน [TASKS](TASKS.md#มือมุมบุคคลที่หนึ่ง-f-scrub-และ-cleaning-task-hud)

## รีวิว P0 ก่อนทำ Lobby และ Main Menu · 30 พฤศจิกายน 2026

**รอ revision ล่าสุดของ Claude** · ตรวจกราฟบน `CleaningSystem` ที่ `ef0b61a43954dbebd27a6c090f79b1851637c02f` ใน `C:/Users/masap/GameLab-Cleaning` ตรงกับ branch บน origin ณ เวลาตรวจ ฐานงานรวมก่อน revision นี้คือ `6a4f7e0` ไม่มี commit ใหม่จากการรีวิว

- ยืนยันว่า Unreal MCP เปิดโปรเจกต์ ScrubbyBooGame จาก worktree ของ Cleaning และเปิด `/Game/ScrubbyBoo/Maps/Lvl_Test_Cleaning` พร้อมกราฟ Player, AnimBP และ Cleaning Tool แล้ว
- ใน revision ที่ตรวจ มุมบุคคลที่หนึ่งซ่อน Manny ทั้งตัวโดยไม่มี mesh แขนแยก และการขยับมือจาก F อยู่ในรอบของ Cleaning ที่ต้องมีเครื่องมือและ dirt สัมผัส Asset Registry ไม่พบ Cleaning Task Widget Blueprint ในโปรเจกต์
- รอตำแหน่ง asset ชุดล่าสุดของ Claude เพื่อทำ P0 ต่อ บันทึกเฉพาะผลตรวจครั้งนี้ ไม่มีการแก้ asset หรือ Compile ใหม่ Lobby และ Main Menu รอให้ปิดประเด็น P0 ดูรายละเอียดและวิธีทดสอบใน [TASKS](TASKS.md#รีวิว-p0-ก่อนพัฒนา-lobby-และ-main-menu)

## การจับและทำความสะอาดแบบผู้เล่นเดียว

- ปรับใน worktree `C:/Users/masap/GameLab-Cleaning` บน `CleaningSystem` ฐาน `6a4f7e049cded26412795eb940b88a1afd17f5a9` ยังไม่มี review commit ของงานนี้
- เมาส์ซ้ายและขวาเหยียดมือและเปิด Hand Collider แยกกันเมื่อมือว่าง วัตถุยึดเพียงกับมือหลักและโอนไปอีกมือเมื่อมือหลักปล่อย ใช้ `GripPointA` จัดอุปกรณ์และ `GripPointB` เป็นเป้า IK ของมือรอง
- กด F ค้างเพื่อถูเมื่อหัวเครื่องมือสัมผัส dirt ตรงชนิด ม็อบใช้กับคราบพื้น ไม้กวาดใช้กับหยากไย่ ใช้ E เมื่อถือถุงเพื่อเก็บขยะ
- ดูรายการ asset ผล Compile และรายการทดสอบใน [TASKS](TASKS.md#การจับและทำความสะอาดแบบกด-f) และดูสัญญาที่ใช้งานใน [INTERFACES](INTERFACES.md#ส่งต่อการเชื่อมแบบผู้เล่นเดียว)

## Unreal MCP ที่ตรวจแล้ว

- **Cleaning (Claude Code):** Editor แยกเปิดโปรเจกต์ `C:/Users/masap/GameLab-Cleaning/ScrubbyBooGame.uproject` ด้วยแฟล็ก EngineWire เดียวกันและ env `MCP_NATIVE_PORT=3001` Claude Code ตั้ง `unreal-engine` แบบ stdio local scope ให้ `UE_PROJECT_PATH=C:/Users/masap/GameLab-Cleaning` และ `UNREAL_MCP_URL=http://127.0.0.1:3001/mcp` ตรวจแล้วว่า `get_project_settings` ตอบ `projectDir` ของ worktree worktree ยังไม่มี Binaries ของตัวเองเพราะ UnrealBuildTool ปฏิเสธการ build ขณะ Live Coding ของ Editor อีกตัวทำงานอยู่ จึงคัดลอก `Binaries/Win64` ที่ build จาก commit เดียวกัน (`2a8f550`) มาใช้ ไฟล์นี้ถูก gitignore

- Unreal Editor 5.6.1 ที่ `C:/Program Files/Epic Games/UE_5.6/Engine/Binaries/Win64/UnrealEditor.exe` ใช้ EngineWire plugin **0.6.0** และ Node package `unreal-engine-mcp-server` **0.6.0** ปลั๊กอินอยู่นอก repository ที่ `%LOCALAPPDATA%/EngineWire/0.6.0-UE5.6/installed/EngineWire/`
- เปิดจาก `C:/Users/masap/Desktop/ScrubbyBooGame - EngineWire.lnk` ตัวเปิดส่ง path ของ `ScrubbyBooGame.uproject` และ `-PLUGIN="<path to EngineWire.uplugin>"` พร้อม `-EnablePlugins=EngineWire,MovieRenderPipeline,MoviePipelineMaskRenderPass` รอบแรก EngineWire โหลดไม่สำเร็จเพราะหา DLL ของ Movie Render Pipeline และ Mask Render Pass ไม่พบตอนโหลดโมดูล การเปิดสองปลั๊กอินที่มากับ Engine ผ่านแฟล็กนี้แก้ได้โดยไม่แก้ `.uproject`
- Codex ลงทะเบียน `unreal-engine` แบบ stdio ใน `C:/Users/masap/.codex/config.toml` ใช้ Node รัน `%LOCALAPPDATA%/EngineWire/0.6.0-UE5.6/client/node_modules/unreal-engine-mcp-server/dist/cli.js` พร้อม `UE_PROJECT_PATH=C:/Users/masap/GameLab` และ `UNREAL_MCP_URL=http://127.0.0.1:3000/mcp` ตัว proxy อ่าน capability token จาก `Saved/MCP/` เก็บค่านั้นในเครื่องเท่านั้น
- เมื่อเริ่มงานที่ต้องแก้ asset ให้เรียก `manage_level.list_levels` ตรวจชื่อโลก และใช้ `search` / `describe` สำหรับ capability ที่จำเป็น หาก MCP ไม่พร้อม ให้รายงาน blocker ตาม Implementation Only
- การตรวจแบบอ่านอย่างเดียวผ่าน Codex สำเร็จทั้งชื่อโปรเจกต์และเวอร์ชัน UE, แผนที่, Actor, Blueprint, สถานะ Editor, ค้นหา capability และภาพ viewport คำขอ HTTP ที่ไม่มี token ได้ 401 การตั้งค่านี้เป็นของเครื่องเมษา

## การหยุดแผน C++ เดิม

- ก่อนรับคำสั่งเปลี่ยนแนวทาง Codex สร้าง `Source/ScrubbyBooGame/Systems/Player/ScrubbyPlayerCharacter.h` และ `ScrubbyPlayerCharacter.cpp` บน `PlayerSystem` ทั้งสองไฟล์ยัง untracked และได้รับการเก็บไว้ตามคำสั่งเมษา P-01 ใหม่อ้างคลาส `Character` ของ Unreal โดยตรงและไม่มี dependency กับสองไฟล์นี้
- ก่อนเปลี่ยนแนวทาง UnrealBuildTool สร้างไฟล์ Visual Studio สำเร็จ คำสั่ง compile Editor target ของ C++ เดิมยังไม่ได้รัน ไม่มีผล Compile Blueprint หรือ PIE ของ P-01
- การอนุมัติแผน C++ เดิมสิ้นสุดแล้ว เมษาอนุมัติ P-01 แบบ Blueprint Single Player และการจัดการไฟล์ C++ เดิมยังต้องขออนุมัติแยก

## Git และโครงสร้างปัจจุบัน

- รอบปรับ workflow ตรวจพบ local branches `main` และ `PlayerSystem` โดย checkout อยู่ที่ `PlayerSystem` commit `2a8f550` มี working directory เดียวและยังไม่มี `CleaningSystem` งาน Player ทุกประเภทใช้ `PlayerSystem` เดิม ทั้งสอง AI ผลัดกันทำงานเมื่อใช้ working directory เดียวกัน
- โครงสร้าง gameplay ปัจจุบันอยู่ใต้ module เดียว `Source/ScrubbyBooGame/` มี `Core/`, `Multiplayer/`, `Shared/`, `Systems/{Player,Grab,AI,Extraction}/` และ template variants ใต้ `Content/ScrubbyBoo/` ใช้ `Blueprints/`, `Maps/`, `Art/`, `Audio/`, `DataAssets/` และ `UI/` ยังไม่มีโฟลเดอร์เฉพาะ Cleaning
- เอกสาร AI อยู่ที่ root และ `Docs/AI/` ส่วน `Docs/Docs/` เป็นโครงสร้างซ้อนที่พบใน working tree ก่อนรอบนี้ การจัดตำแหน่งเอกสารอ้างอิงต้องขออนุมัติก่อน

## ผลสำรวจ

- `PlayerSystem` อยู่ที่ `2a8f550` ตรงกับ `main` และ ref `origin/main` ที่มีอยู่ในเครื่อง ไม่มี staged changes หรือการเปลี่ยนแปลงใน `Source/`, `Config/` และ `Content/` ตอนตรวจครั้งแรก ก่อนแก้เอกสารพบ `Docs/MultiplayerArchitecture.md` และ `Docs/TeamWorkflow.md` แสดงเป็น deleted ส่วนไฟล์ชื่อเดียวกันใต้ `Docs/Docs/` ยัง untracked และตรงกับ blob ใน `HEAD` ทั้งสองไฟล์ ยังพบ Technical Architecture และเอกสาร AI ฉบับเก่าเป็น untracked ไม่มีหลักฐานว่าใครเป็นผู้ย้ายไฟล์
- โปรเจกต์มี runtime module เดียวชื่อ `ScrubbyBooGame` พร้อม Game และ Editor targets ใช้ Enhanced Input และมี StateTree, GameplayStateTree และ ModelingToolsEditorMode ใน project descriptor ส่วน NetCore และ OnlineSubsystem ปรากฏเป็นแผนในเอกสารหรือคอมเมนต์ ยังไม่ได้ประกาศเป็น dependency ของ module นี้
- `Core/` มี Character, PlayerController, GameMode และ CameraManager จาก First Person template ส่วน `Variant_Horror/` และ `Variant_Shooter/` เป็นตัวอย่างอ้างอิง `Systems/Player/`, `Grab/`, `AI/`, `Extraction/`, `Shared/` และ `Multiplayer/` มีเพียง scaffold ยังไม่มีโฟลเดอร์ `Systems/Cleaning/` หรือ asset เกมจริงใต้ `Content/ScrubbyBoo/` ใน checkout นี้
- `DefaultEngine.ini` ตั้ง `Lvl_FirstPerson` และ `BP_FirstPersonGameMode` เป็นค่าเริ่มต้น ส่วน `DefaultEditor.ini` มี SimpleMap ที่อ้าง path ตัวอย่างเดิมซึ่งไม่พบใน Content ต้องตั้ง pawn ทดสอบให้ถูกใน Editor เพื่อให้ผลทดสอบใช้ตัวละครใหม่ ตรวจแล้วว่ามี `IMC_Default`, `IMC_MouseLook`, `IA_Move`, `IA_Look`, `IA_MouseLook` และ `IA_Jump` จาก template
- `.uproject` ระบุ EngineAssociation `5.6` และ `Engine/Build/Build.version` ของ UE_5.6 บนเครื่องยืนยัน patch 5.6.1 มีไฟล์ Git LFS ของ Manny, Quinn, `SK_Mannequin`, `PA_Mannequin` และ `ABP_Unarmed` ใช้ Manny เป็นโมเดลชั่วคราว ยังไม่ได้ตรวจการโหลดและความเข้ากันของ mesh, skeleton, physics asset และ AnimBP ใน Editor
- อ่าน WorkPlan V1 ครบ 11 หน้า พบไฟล์ในเครื่องที่ `C:/Users/masap/Downloads/Scrubby Boo!_WorkPlan Version 1.pdf` เอกสารยังไม่มีสำเนาใน checkout จึงต้องให้ผู้ทำงานต่างเครื่องเข้าถึงฉบับเดียวกันก่อนอ้าง requirement อ่าน Technical Architecture v0.1 และเอกสาร Markdown ทั้งหมดใน `Docs/` แล้ว เอกสาร architecture และ team workflow อยู่ใต้ `Docs/Docs/` ส่วน root `CLAUDE.md` กับ `INTERFACES.md` ถูกเพิ่มในรอบวางแผนก่อนหน้า

## ความขัดแย้งและเรื่องที่ต้องยืนยัน

| หลักฐาน | แนวทางรอบนี้ |
| --- | --- |
| WorkPlan หน้า 8 ระบุ Ghost AI ให้โชต ส่วนบันทึกหน้า 9–10 ใส่ชื่อเมษาใน AI State Machine | ยึดขอบเขตล่าสุดจากเมษา ให้ Ghost AI, Voice Interaction และ Multiplayer infrastructure เป็นระบบคุ้มครอง ส่งประเด็น ownership ให้ทีมยืนยันเมื่อต้องเชื่อมงาน |
| WorkPlan หน้า 8 และ 11 มี UI ในแผนของเมษา | พัก UI ตามคำสั่งล่าสุด ให้ Cleaning ส่งข้อมูลสถานะสำหรับการเชื่อมในอนาคต |
| AGENTS ฉบับเก่าระบุผู้ใช้เป็น Multiplayer Core Dev/Git Manager และใช้ quota, extraction และ valuables เป็นตัวอย่างแกนเกม เอกสาร AI เดิมให้ Claude วางแผน/รีวิวเป็นค่าเริ่มต้น | เมษาเป็น Gameplay Developer, Codex ทำ Player/Physics และ Claude Code ทำ Cleaning ยึด 100% Cleaning แล้วไปจุดออกตาม WorkPlan หน้า 2 และ 9 ให้ Multiplayer Architecture กำกับวิธีทำ replication |
| Technical Architecture เสนอ phases, Physics Handle และ state ของ body physics ส่วน WorkPlan มีทั้งข้อสรุปและค่าทดลอง | ใช้เป็นตัวเลือกทางเทคนิค ค่าแรงชน ระยะถือ การยกสองคน เวลาลุก การคืนอุปกรณ์ที่เอื้อมไม่ถึง การนับเศษเพิ่ม และ death/revival ยังต้องยืนยันก่อนทำส่วนที่เกี่ยวข้อง |
| Team Workflow §5.2–5.3 ใช้ `feat/` และ `fix/` จาก `main` พร้อมขั้นตอน push/merge/ลบ branch | งานของเมษาใช้ branch ตามระบบและขออนุมัติตาม [AGENTS.md](../../AGENTS.md) ส่วนโครงสร้าง การแบ่งไฟล์ และการตั้งชื่อให้ยึด Team Workflow |
| Team Workflow จัดระบบหยิบและ Object Physics ไว้ใน `Systems/Grab/` และกัน `Shared/` ไว้สำหรับสัญญากลาง | ยืนยันเจ้าของและไฟล์จริงของ Hold/Object Physics ก่อนทำ P-03 ใช้โฟลเดอร์เดิมตามหน้าที่และสิทธิ์ ห้ามทำระบบหยิบซ้ำใน `Systems/Player/` การแก้ `Shared/` ต้องได้รับอนุญาต |

## สถานะ architecture review

- ผลตรวจอิสระจากซอร์สและ WorkPlan หน้า 1–2 และ 9 ปรากฏใน [แผน P-01](TASKS.md) และ [สัญญาร่วม](INTERFACES.md) ข้อเสนอ P-01 ใช้ `ACharacter` กับกล้องอ้างอิง pawn แยกจาก socket `head` ของ template และเลือกตัวละครผ่าน GameMode Override ในแผนที่ทดสอบ เพราะค่าโปรเจกต์เดิมชี้ไปที่ First Person template
- 27 พฤศจิกายน 2026 11:53 น. Claude Code รีวิวแผน P-01 และสัญญาร่วมฉบับที่ Codex อัปเดตเวลา 11:50–11:51 น. แล้ว ข้อค้นพบ R-01 ถึง R-12 อยู่ใน [TASKS](TASKS.md#ผลรีวิวสถาปัตยกรรมโดย-claude-code--รอเมษาตัดสิน) สรุปว่าแนวทาง P-01 ใช้ได้ (`ACharacter` และกล้องยึด capsule ช่วยแก้ปัญหากล้องขึ้นกับ socket `head` ที่ ragdoll จะพาเหวี่ยง) หากเมษาเลือกชื่อคลาส/Blueprint ถาวรก่อน ส่วน P-02 ขึ้นไปยังไม่พร้อม เพราะสัญญาร่วมต้องใช้ `Shared/` ยังไม่มีการใช้งานแบบต่อเนื่อง (BeginUse/EndUse) และยังไม่ได้เลือก network model ของการถือ ยังไม่ได้ build หรือทดสอบใน Editor
- ข้อคิดเห็น R-01 ถึง R-12 เป็นรีวิวแผนเดิม เก็บไว้เพื่ออ้างอิง ข้อเสนอใหม่ของ PC-01 ใช้ Blueprint Interface ที่เสนอในโฟลเดอร์ Content เดิม แผน Blueprint P-01 ไม่ต้องรอสัญญานี้

## จุดติดขัดและการตรวจสอบที่ยังค้าง

- P-01 ได้รับอนุมัติชุด Blueprint และ test map ตาม [TASKS](TASKS.md) ส่วน PC-01 ต้องยืนยันผู้ดูแล path, pins และ authority ก่อนสร้าง BPI ให้เมษาหรือทีมจัดเตรียม `CleaningSystem` ตาม workflow
- Unreal MCP ใช้งานกับ Editor ได้จริงและใช้สร้าง แก้ ตรวจกราฟ และ Compile Blueprint ของ P-01 แล้ว
- บันทึก P-01 ใน [TASKS](TASKS.md) เป็นประวัติจากก่อนเปลี่ยน workflow ส่วนผล gameplay ของต้นแบบ Physics Grab ปัจจุบันรอเมษายืนยัน
- ใช้ [TASKS](TASKS.md) สำหรับลำดับงาน และ [INTERFACES](INTERFACES.md) สำหรับจุดเชื่อม Player–Cleaning

### MainCha2 · การแก้ pose ใน Player Blueprint

**IMPLEMENTED - PENDING MANUAL TEST** · Codex · `PlayerSystem` ฐาน `f2eaf8c` · Compile และ Save ผ่าน · รายละเอียดและวิธีทดสอบอยู่ใน TASKS หัวข้อ MainCha2
