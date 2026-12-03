# ScrubbyBooGame — Multilingual Composite Font Setup (EN + TH + JA)

Unreal Engine's default UI font (`Roboto`) does **not** include Thai or Japanese glyphs, so Thai/Japanese spell incantations or floating subtitles render as empty boxes (`□□□`) unless you use a **Composite Font**.

Follow this 2-minute setup once in Unreal Editor.

---

## Step 1: Download the Free Noto Fonts

Run the included helper script from the repository root:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\SetupFonts.ps1
```

This downloads 6 free **SIL Open Font License (OFL 1.1)** static font files into `Tools/Fonts/`:
- `NotoSans-Regular.ttf` / `NotoSans-Bold.ttf` (English / Latin + digits/punctuation)
- `NotoSansThai-Regular.ttf` / `NotoSansThai-Bold.ttf` (Thai consonants, vowels, tone marks)
- `NotoSansCJKjp-Regular.otf` / `NotoSansCJKjp-Bold.otf` (Japanese Hiragana, Katakana, Kanji)

---

## Step 2: Import Font Faces into Unreal Engine

1. Open `ScrubbyBooGame` in Unreal Editor.
2. In the **Content Browser**, navigate to `Content/ScrubbyBoo/UI/Fonts/` (create the folder if it doesn't exist).
3. Drag-and-drop all 6 files from `Tools/Fonts/` into `Content/ScrubbyBoo/UI/Fonts/`.
4. When Unreal asks whether to create Font / Font Face assets:
   - Choose **Yes** (or create a **Font Face** asset for each `.ttf`/`.otf` file).
   - You should end up with 6 Font Face assets (`NotoSans-Regular`, `NotoSans-Bold`, `NotoSansThai-Regular`, `NotoSansThai-Bold`, `NotoSansCJKjp-Regular`, `NotoSansCJKjp-Bold`).

---

## Step 3: Create the Composite Font Asset

1. Right-click in `Content/ScrubbyBoo/UI/Fonts/` → **User Interface → Font**.
2. Name it `Font_ScrubbyBoo_Multilingual` and double-click to open it.
3. Set **Font Cache Type** = `Runtime` (default in UE5).
4. In **Default Font Family**:
   - Add `Regular` → select `NotoSans-Regular`
   - Add `Bold` → select `NotoSans-Bold`
5. In **Sub-Font Families**, click `+` to add **two** fallback sub-fonts:

### Sub-Font 0 — Thai
- **Sub-Font Name**: `Thai`
- **Character Ranges**:
  - `Min`: `0x0E00`, `Max`: `0x0E7F` (Thai block)
- **Font Family**:
  - `Regular` → `NotoSansThai-Regular`
  - `Bold` → `NotoSansThai-Bold`

### Sub-Font 1 — Japanese
- **Sub-Font Name**: `Japanese`
- **Character Ranges**:
  - Range 0: `Min`: `0x3000`, `Max`: `0x30FF` (CJK Symbols, Hiragana, Katakana)
  - Range 1: `Min`: `0x31F0`, `Max`: `0x31FF` (Katakana Phonetic Extensions)
  - Range 2: `Min`: `0x4E00`, `Max`: `0x9FFF` (CJK Unified Ideographs / Kanji)
  - Range 3: `Min`: `0xFF00`, `Max`: `0xFFEF` (Halfwidth / Fullwidth Forms)
- **Font Family**:
  - `Regular` → `NotoSansCJKjp-Regular`
  - `Bold` → `NotoSansCJKjp-Bold`

6. **Save** `Font_ScrubbyBoo_Multilingual`.

---

## Step 4: Assign in UMG Widgets

In any VoiceCasting UMG widget (`WBP_ChantHUD`, `WBP_FloatingArcaneSubtitle`, `WBP_Spellbook`, etc.):
- Select each `TextBlock` / `EditableTextBox` / `RichTextBlock`.
- Under **Appearance → Font → Font Family**, pick `Font_ScrubbyBoo_Multilingual` (and choose `Regular` or `Bold` for Typeface).
- Test by entering `"Ignis เพลิงอัคคี 紅蓮の炎"` — all 3 scripts render cleanly in the same text block.
