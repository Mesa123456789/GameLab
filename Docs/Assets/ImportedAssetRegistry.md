# Scrubby Boo! | External asset registry

Prepared on AssetIntegration from 4333b74 for UE 5.6.1. All imports are development static meshes. Source archives remain outside Git in the supplied Downloads/Asset folder. Reimport derivatives and manifests are in the adjacent ScrubbyBoo-AssetIntegration folder on the importing machine.

## Static mesh browser

Open `/Game/ScrubbyBoo/Art/ImportedAssets/AllAssets` with recursive folder viewing enabled to browse all 69 static meshes. The six folders contain only Static Mesh assets. Materials and textures stay in their original pack folders. Use Unreal's Migrate action with dependencies when transferring a mesh.

| Folder | Meshes | Contents |
|---|---:|---|
| CleaningEquipment | 3 | Cart and two buckets |
| Decorations | 17 | Artwork, rugs, lights, sculpture and ornaments |
| Environment | 12 | Walls, floor, ceiling, trim, windows, step and fireplace |
| Furniture | 20 | Seating, tables, cabinets, lockers, piano and vanity |
| Props | 13 | Books, towels, hanger, gramophone, phone, sink and accessories |
| Trash | 4 | Three bags and food debris |

## Inspect the collection

Open `/Game/ScrubbyBoo/Maps/AssetShowcase/Lvl_AssetShowcase`. Follow the burgundy aisle along +X. Cleaning and trash come first, followed by props, decor, rehearsal furniture, curios, dressing room furniture, lounge pieces, joinery and finishes. The rehearsal and backstage examples flank the entrance. The five large shell parts share their original relative transforms at the far end. Use the Outliner folders or select an actor and press F to focus.

`Lvl_AssetShowcase_Environment` in the same folder isolates the salon with a reading corner and a dinner setting. Both maps use existing mesh references. No gameplay logic, automated PIE or production map changes. Lighting uses a movable sun, sky capture and localized amber lights. The five plain gallery finishes are under ImportedAssets/Materials.

## Rights and source links

- [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) permits commercial adaptation with attribution. Keep the linked title, author, license and change notes in credits. Retain any notices from the source.
- [CC0](https://creativecommons.org/publicdomain/zero/1.0/) permits commercial reuse without required attribution. Museum credits retained.
- [Fab Standard](https://www.fab.com/eula) permits commercial incorporation under a valid license. No attribution required. Keep source assets private to project collaborators. No standalone redistribution. Listing terms checked, account receipts and purchase tier were not verified. Confirm entitlement before external sharing.
- **Hold** means no verified rights or source file for this project. Missing entries have no Unreal package. No purchases made.

Paths below are relative to `/Game/ScrubbyBoo/Art/ImportedAssets/`. Triangles are UE LOD0 totals for unique meshes. Texture sizes are maximum edge lengths. Boxes count meshes with one simple box. Other meshes have no simple collision. No simulated physics. Meshes have a single LOD. Profile before production use.

| Source | Creator | License | Original | Material / texture pack or shared mesh | Meshes | Triangles | Max px | Boxes | Status |
|---|---|---|---|---|---:|---:|---:|---:|---|
| [Sketchfab · Retro / PSX-like Spooky House Pieces](https://sketchfab.com/3d-models/retro-psx-like-spooky-house-pieces-452c8783fd96456387f9f84fe8d05b94) | turnip_liker | CC BY 4.0 | FBX | Furniture/Spooky | 16 | 4864 | 1024 | 7 | Imported |
| [Sketchfab · Gramophone](https://sketchfab.com/3d-models/gramophone-896398c16ed94dbba416a04ecc3f8f01) | dylanheyes | CC BY 4.0 | FBX | Props/Gramophone | 1 | 31297 | 1024 | 0 | Imported |
| [Sketchfab · Modular Vintage Living Room - Game Ready PBR](https://sketchfab.com/3d-models/modular-vintage-living-room-game-ready-pbr-d83c3f837bae4c9aa52fafc476500386) | Renend Studio | CC BY 4.0 | GLB | Environment/Salon | 34 | 45592 | 1024 | 11 | Imported |
| [Sketchfab · Rusty Industrial Wardrobe](https://sketchfab.com/3d-models/rusty-industrial-wardrobe-4543aa4f542c46c3945c22568423cade) | Nikoleta.Zhecheva | CC BY 4.0 | FBX | Furniture/Wardrobe | 1 | 1323 | 1024 | 1 | Imported |
| [Sketchfab · Vintage Wooden Armchair - Low Poly / Game Ready](https://sketchfab.com/3d-models/vintage-wooden-armchair-low-poly-game-ready-2b7ae6f828844ee4a64c7417a7b78486) | Renend Studio | CC BY 4.0 | GLB | AllAssets/Furniture/SM_Salon_Armchair | 1 | 1180 | 1024 | 1 | Shared |
| [Sketchfab · Cry Eye Framed Painting - low poly](https://sketchfab.com/3d-models/cry-eye-framed-painting-low-poly-63e6b90e9a9e4a1ba5fe34a5ec7a1c1c) | Karolina Renkiewicz | Hold | Unknown | — | — | — | — | — | Disabled |
| [Sketchfab · Old Dirty Pedestal Sink - Low Poly / PBR](https://sketchfab.com/3d-models/old-dirty-pedestal-sink-low-poly-pbr-4a9095d3540144c7bd8bcefe0de2a227) | Renend Studio | CC BY 4.0 | GLB | Props/Sink | 1 | 2110 | 1024 | 1 | Imported |
| [Sketchfab · Character - Thai Shrine Statue](https://sketchfab.com/3d-models/character-thai-shrine-statue-88f0eaacbd42433f9ab8a07f8d659a16) | KimtueKP | Hold | Unknown | — | — | — | — | — | Disabled |
| [Sketchfab · Walking Buddha](https://sketchfab.com/3d-models/walking-buddha-de43d1860fe24ad0878c357d253df58b) | Minneapolis Institute of Art | CC0 | OBJ | Decorations/Buddha | 1 | 29244 | 1024 | 0 | Imported |
| [Sketchfab · 1919.573.b Burial Urn (lid)](https://sketchfab.com/3d-models/1919573b-burial-urn-lid-e508811bfc6449258ab93d511bd3a19d) | Cleveland Museum of Art | CC0 | OBJ | Decorations/UrnLid | 1 | 11998 | 1024 | 0 | Imported |
| [Sketchfab · Construction site trash heap](https://sketchfab.com/3d-models/construction-site-trash-heap-abd43496d1db4341a654e0b9a0229762) | Blue Scans | Hold | Unknown | — | — | — | — | — | Disabled |
| [Fab · changing room assets for ue4 and uinity](https://www.fab.com/listings/d83a90f4-6ed4-49ec-ae44-6fd683e66cd2) | Block 3D | CC BY 4.0 | FBX | Furniture/Changing | 7 | 18811 | 1024 | 3 | Imported |
| [Fab · Cleaning cart](https://www.fab.com/listings/b21c3da5-f2c3-40a3-9d35-525d4c41d11e) | MGYT | Fab Standard | FBX | CleaningEquipment/Cart | 1 | 25100 | 1024 | 1 | Imported |
| [Fab · Pair of buckets](https://www.fab.com/listings/cf61646c-5f07-4139-8404-7f955cdcca18) | Sousinho Games | Fab Standard | glTF | CleaningEquipment/Buckets | 2 | 10552 | 1024 | 0 | Imported |
| [Fab · Bin Bags - Realistic (Game-ready Low Poly)](https://www.fab.com/listings/ca7a7df6-0fe1-4c86-b0f7-32be996907d6) | 2AwesomeWork | Fab Standard | FBX | Trash/Bags | 3 | 9540 | 1024 | 0 | Imported |
| [Fab · Urban Trash Food Pile Mixed Rotten 02](https://www.fab.com/listings/390b2258-f196-4ce0-82ac-f84b97bc55d3) | Quixel Megascans | Fab Standard | FBX | Trash/Food02 | 1 | 11976 | 1024 | 0 | Imported |
| [Fab · Urban Trash Food Pile Mixed Rotten 01](https://www.fab.com/listings/2ad6f353-32c8-429e-a3fc-3b06cf0361de) | Quixel Megascans | Fab Standard | FBX | — | — | — | — | — | Missing |

## Placement and changes

- **Spooky** — Keep the pixel-art props together in the rehearsal vignette. Reused dark wood and red cover textures where source filenames were missing. Oil lamp glass is opaque. Check third-party texture rights before shipping.
- **Gramophone** — Feature prop for the supper table. Nine slots. Handle uses brown instead of a missing color map. No chrome normal supplied. Avoid dense repetition.
- **Salon** — Warm wood, plaster, framed art and worn upholstery suit the foyer. Use shell as a set, not a grid kit. Windows and foliage use masked opacity. Check glass against lit backgrounds.
- **Wardrobe** — Backstage storage. Keep the door static. No tangent normals supplied for rubber or plastic. World-space maps excluded.
- **Armchair** — Green upholstery for a reading corner. Same 1,180 triangles and identical hashes for all three textures as the Salon armchair. Reused that mesh at its room scale.
- **Cry Eye** — Download disabled. No license grant verified. Obtain the creator’s licensed file before use.
- **Sink** — Worn ceramic for service washrooms. Compare faucet scale against the changing room vanity.
- **Thai Shrine** — Download disabled. No usage grant verified. Review cultural context before placement.
- **Buddha** — Use as a curated display, separate from debris. Reduced scan for inspection. Original OBJ lacks MTL. Rebuilt from supplied maps.
- **UrnLid** — Lid only. Keep on a raised display. Reduced scan. Original OBJ lacks MTL. Rebuilt from supplied maps.
- **Construction heap** — Download disabled. No license grant verified. Source listing reports 749,974 faces.
- **Changing** — Use blue lockers and bench in dressing rooms. Towel with default source material uses towel 03. Repeated folded towel shares one mesh.
- **Cart** — Bright service cart for the backstage vignette. Reduced geometry. Yellow surfaces and black frame use approximate base colors. FBX references metal_specular.jpg but no connected specular map was recovered.
- **Buckets** — Worn buckets pair with cart. Handles baked into static display meshes. Check pivots before interactive use.
- **Bags** — Three dark bags share a texture set. Keep away from dark walls. Paid listing, verify project entitlement before release.
- **Food02** — Photoreal open scan for sparse use. Raw 998,141 triangles and 8K maps reduced on a working copy. Keep flat against floor.
- **Food 01** — No archive supplied. Use the Fab listing to acquire a licensed FBX with maps. Prefer a lower tier than Raw.

## Technical review

Blender staging applied transforms, centered floor pivots, grouped components, deduplicated repeated pieces and exported FBX. Omitted the Spooky preview enclosure. Source scale multipliers were Salon 0.8, Spooky 0.5, wardrobe 1.35, sink 0.8, changing room 0.9, gramophone 0.2, cart 0.21, buckets 0.75, Buddha 0.085 and 1 elsewhere. These are presentation choices. The separate armchair uses Salon dimensions. Preserved full originals outside Content. Inspection derivatives of Buddha, urn lid, cart and Food02 were simplified. All dimensions below are measured after import.

The wall shell measures about 10.69 × 16.95 × 3.82 m. The floor measures 10.14 × 16.76 m. Ceiling underside sits at 3.60 m. Trim and paneling follow the source alignment. The separate wall spans 3.14 m, floor tile 2.39 × 2.42 m and step 0.80 × 2.77 × 0.21 m. Do not assume a common snap interval. No independent door kit verified. Keep the retro textures in a separate grouping from realistic scans.

Textures capped at 1024 pixels for development. Reconstructed PBR inputs, including packed green roughness and blue metallic where applicable. Converted OpenGL normal green channels for glTF and cart. Review remaining FBX/OBJ normal conventions visually. Shader work is primarily texture sampling, with masked cutouts and a sconce emissive multiplier. No blanket Nanite enablement.

Both maps reloaded in a fresh UE commandlet. Checked placed mesh coverage, assigned slots, texture inputs, color space and physics flags. Asset Registry also reports the all-black cart metallic texture on three gramophone materials (Body, Trim, Vinyl Tray). It resolves locally and those metallic inputs use zero. Migrate dependencies together. UE flagged near-zero tangents or binormals on Cart, Changing HangingTowel, Salon Armchair, Cabinet, Cornice, LongCabinet and Spooky Cross, Piano, SheetMusic. Inspect highlights before production. No rendered review, shader cost capture, light bake or walk test. Confirm clipping, transparency, collision fit and brightness manually before promotion.

Estimated full mip texture budget is 120.8 MiB for 164 unique textures at 4 bpp opaque or 8 bpp alpha/normal with mip overhead. Streaming, actual compression and non-power-of-two images affect residency. Geometry, shaders and engine overhead excluded.

## Mesh audit

| Static mesh under AllAssets | X × Y × Z cm | Triangles | Slots | Simple collision |
|---|---|---:|---:|---|
| CleaningEquipment/SM_Buckets_LargeBucket | 61.88 × 46.0 × 25.22 | 3540 | 1 | None |
| CleaningEquipment/SM_Buckets_SmallBucket | 31.31 × 48.52 × 51.89 | 7012 | 1 | None |
| CleaningEquipment/SM_Cart | 65.2 × 138.82 × 100.41 | 25100 | 4 | Box |
| Decorations/SM_Buddha | 43.46 × 54.39 × 167.96 | 29244 | 1 | None |
| Decorations/SM_UrnLid | 9.86 × 9.83 × 17.48 | 11998 | 1 | None |
| Furniture/SM_Salon_Armchair | 60.0 × 61.72 × 84.01 | 1180 | 1 | Box |
| Furniture/SM_Salon_Bookcase | 172.71 × 185.75 × 302.06 | 1456 | 2 | None |
| Furniture/SM_Salon_Cabinet | 216.47 × 61.76 × 333.13 | 2478 | 1 | Box |
| Environment/SM_Salon_Ceiling | 1034.36 × 1675.52 × 19.26 | 7237 | 1 | None |
| Decorations/SM_Salon_CeilingRose | 254.18 × 254.48 × 13.54 | 318 | 1 | None |
| Decorations/SM_Salon_Chandelier | 107.04 × 110.64 × 102.49 | 5450 | 1 | None |
| Furniture/SM_Salon_CoffeeTable | 128.59 × 63.31 × 67.3 | 1284 | 1 | Box |
| Environment/SM_Salon_Cornice | 1021.94 × 1675.8 × 44.53 | 838 | 1 | None |
| Environment/SM_Salon_CorniceStrip | 406.36 × 15.5 × 44.53 | 136 | 1 | None |
| Furniture/SM_Salon_DiningChair | 55.36 × 59.22 × 81.47 | 766 | 1 | Box |
| Furniture/SM_Salon_DiningTable | 218.96 × 110.19 × 73.97 | 1684 | 1 | Box |
| Furniture/SM_Salon_EndTable | 95.91 × 70.74 × 49.94 | 980 | 1 | Box |
| Environment/SM_Salon_Fireplace | 167.98 × 82.4 × 379.53 | 668 | 2 | None |
| Environment/SM_Salon_Floor | 1013.74 × 1675.52 × 0.0 | 18 | 1 | None |
| Environment/SM_Salon_FloorTile | 239.08 × 242.27 × 0.0 | 2 | 1 | Box |
| Decorations/SM_Salon_Lamp | 28.08 × 28.15 × 56.89 | 1832 | 1 | None |
| Decorations/SM_Salon_Landscape | 128.83 × 3.63 × 81.33 | 34 | 1 | None |
| Furniture/SM_Salon_LongCabinet | 422.8 × 61.76 × 333.13 | 4680 | 1 | Box |
| Decorations/SM_Salon_LongRug | 372.01 × 612.4 × 1.89 | 276 | 1 | None |
| Props/SM_Salon_Napkins | 11.21 × 11.21 × 23.69 | 192 | 1 | None |
| Environment/SM_Salon_Paneling | 1013.74 × 1678.19 × 104.16 | 246 | 1 | None |
| Decorations/SM_Salon_Portrait | 67.08 × 3.28 × 98.93 | 34 | 1 | None |
| Props/SM_Salon_Radiator | 143.25 × 22.37 × 88.84 | 1916 | 1 | None |
| Decorations/SM_Salon_Rug | 523.83 × 365.58 × 1.89 | 276 | 1 | None |
| Decorations/SM_Salon_Sconce | 25.41 × 40.33 × 44.26 | 2593 | 1 | None |
| Decorations/SM_Salon_Seascape | 129.38 × 3.28 × 76.73 | 34 | 1 | None |
| Furniture/SM_Salon_Sofa | 201.18 × 80.29 × 112.66 | 5164 | 1 | Box |
| Environment/SM_Salon_Step | 79.85 × 276.77 × 21.37 | 64 | 1 | Box |
| Props/SM_Salon_Telephone | 24.53 × 35.07 × 14.61 | 1790 | 1 | None |
| Decorations/SM_Salon_Vase | 21.87 × 22.9 × 35.79 | 576 | 2 | None |
| Environment/SM_Salon_Wall | 313.62 × 34.05 × 382.5 | 12 | 1 | Box |
| Environment/SM_Salon_Walls | 1068.96 × 1695.33 × 382.5 | 520 | 1 | None |
| Environment/SM_Salon_Window | 205.08 × 71.05 × 260.05 | 429 | 1 | None |
| Environment/SM_Salon_WindowNarrow | 113.2 × 197.11 × 247.32 | 429 | 1 | None |
| Furniture/SM_Changing_Bench | 26.6 × 242.17 × 39.78 | 500 | 1 | Box |
| Props/SM_Changing_FoldedTowel | 36.67 × 36.34 × 5.81 | 3132 | 1 | None |
| Props/SM_Changing_Hanger | 8.82 × 184.28 × 13.7 | 1472 | 1 | None |
| Props/SM_Changing_HangingTowel | 14.17 × 20.16 × 68.63 | 5041 | 1 | None |
| Furniture/SM_Changing_Lockers | 70.09 × 190.4 × 211.41 | 4684 | 1 | Box |
| Props/SM_Changing_Towel | 30.86 × 64.41 × 6.87 | 2058 | 1 | None |
| Furniture/SM_Changing_Vanity | 270.05 × 62.45 × 99.45 | 1924 | 3 | Box |
| Props/SM_Spooky_BlueBook | 26.38 × 24.36 × 5.06 | 44 | 2 | None |
| Decorations/SM_Spooky_Candle | 12.85 × 12.53 × 28.6 | 532 | 3 | None |
| Decorations/SM_Spooky_Carpet | 275.08 × 196.48 × 0.0 | 2 | 1 | None |
| Furniture/SM_Spooky_Chair | 44.3 × 41.99 × 97.59 | 448 | 2 | Box |
| Decorations/SM_Spooky_Cross | 13.62 × 22.74 × 44.48 | 298 | 1 | None |
| Furniture/SM_Spooky_DiningChair | 52.11 × 44.74 × 97.9 | 868 | 2 | Box |
| Decorations/SM_Spooky_DogPortrait | 79.05 × 7.9 × 98.81 | 20 | 2 | None |
| Decorations/SM_Spooky_OilLamp | 21.33 × 21.74 × 35.26 | 484 | 3 | None |
| Props/SM_Spooky_OpenBook | 30.54 × 34.49 × 5.63 | 88 | 3 | None |
| Furniture/SM_Spooky_Piano | 139.31 × 67.0 × 140.98 | 616 | 2 | Box |
| Props/SM_Spooky_RedBook | 25.85 × 26.51 × 4.87 | 44 | 2 | None |
| Props/SM_Spooky_SheetMusic | 21.1 × 4.4 × 25.59 | 12 | 1 | None |
| Furniture/SM_Spooky_SideTable | 72.84 × 76.59 × 69.5 | 554 | 2 | Box |
| Furniture/SM_Spooky_Stool | 38.43 × 21.07 × 46.75 | 208 | 2 | Box |
| Furniture/SM_Spooky_Table | 71.96 × 151.62 × 57.43 | 144 | 1 | Box |
| Furniture/SM_Spooky_TallCabinet | 49.05 × 74.27 × 184.38 | 502 | 2 | Box |
| Furniture/SM_Wardrobe | 61.3 × 105.16 × 176.98 | 1323 | 4 | Box |
| Props/SM_Gramophone | 54.33 × 46.42 × 72.16 | 31297 | 9 | None |
| Props/SM_Sink | 72.5 × 49.28 × 92.36 | 2110 | 1 | Box |
| Trash/SM_Bags_Bag1 | 26.22 × 28.85 × 37.4 | 3180 | 1 | None |
| Trash/SM_Bags_Bag2 | 26.33 × 20.17 × 20.21 | 3180 | 1 | None |
| Trash/SM_Bags_Bag3 | 18.44 × 18.11 × 28.9 | 3180 | 1 | None |
| Trash/SM_Food02 | 54.12 × 49.83 × 4.94 | 11976 | 1 | None |

## Original files

| Archive | SHA-256 |
|---|---|
| 1919573b-burial-urn-lid.zip | db76f606b4ac177448b0ea20e89cb888021a02e765ad5ea01057d51e28db3d1b |
| changing-room-assets-for-ue4-and-uinity.zip | 51965b53570b9387a738fb9345eb8c78511ed5ca267912cdbbcb9010137df49d |
| cleaning_cart.fbx | fd1ebbc6ce92e5d47514e08a234dc8528077fc87a47f38260217680d68361e72 |
| gramophone.zip | c088a315e4ffaf8f1c59e115b92301dcaac296ed01586b4bfc278353b46ea56a |
| modular-vintage-living-room-game-ready-pbr.zip | 09e6ce8628779b2fdea80ac01f41f8ae5bb459dc5372d740830500b411e91b2f |
| old-dirty-pedestal-sink-low-poly-pbr.zip | f4689d3dee9a8b6e712131fed77efd84041553c2c350a1d2d7d95a2140a9cc2c |
| pair_of_buckets_gltf.zip | 7057cdfb7e738712c86598a3cba59313f2456e7425121d4f4d33ce95b5c9c8eb |
| retro-psx-like-spooky-house-pieces.zip | 0921d88cad587fbb8713921d49f2458dd5cdd6d4596b493872e8b3446072bf89 |
| rusty-industrial-wardrobe.zip | f8239f97d8a541ae5817135ff4069fd3cb6da375de6b8ecce6109787c99313c4 |
| trash_fbx.zip | ff1af89e55af182babc360c059b3a1c80ce4092077cd7b1ef596757f45853e7d |
| urban_trash_food_pile_mixed_rotten_02_ybwgecyh4jgns_raw.zip | ce275c63bbf7e9a2ce10db01d3255740440d5adbcb324df42815e3eedbea5e80 |
| vintage-wooden-armchair-low-poly-game-ready.zip | bcb2feaf5c9bea2cf14021191adfb6458e4812b072c9968dcc725c79d1f0b1dd |
| walking-buddha.zip | 8cf9cc2f872f55c5389745d4e50079a7dc616c00080b30a7c51619c839d4da11 |
