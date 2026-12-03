<#
.SYNOPSIS
    Downloads official free (SIL Open Font License) Noto Sans fonts for English, Thai, and Japanese
    so UE5 UMG Composite Fonts render multilingual VoiceCasting subtitles without missing-glyph boxes.
.DESCRIPTION
    Downloads static Regular and Bold font files into Tools\Fonts\:
      - NotoSans-Regular.ttf / NotoSans-Bold.ttf (Latin / English)
      - NotoSansThai-Regular.ttf / NotoSansThai-Bold.ttf (Thai)
      - NotoSansCJKjp-Regular.otf / NotoSansCJKjp-Bold.otf (Japanese Kanji + Hiragana + Katakana)
    After running this script, import the files into Unreal Editor under Content/ScrubbyBoo/UI/Fonts/
    following Docs/VoiceCastingFontSetup.md.
#>

$ErrorActionPreference = 'Stop'

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$OutDir = Join-Path $ScriptDir 'Fonts'
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

$Fonts = @(
    @{
        File = 'NotoSans-Regular.ttf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-fonts/main/hinted/ttf/NotoSans/NotoSans-Regular.ttf'
        MinBytes = 100000
    },
    @{
        File = 'NotoSans-Bold.ttf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-fonts/main/hinted/ttf/NotoSans/NotoSans-Bold.ttf'
        MinBytes = 100000
    },
    @{
        File = 'NotoSansThai-Regular.ttf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-fonts/main/hinted/ttf/NotoSansThai/NotoSansThai-Regular.ttf'
        MinBytes = 20000
    },
    @{
        File = 'NotoSansThai-Bold.ttf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-fonts/main/hinted/ttf/NotoSansThai/NotoSansThai-Bold.ttf'
        MinBytes = 20000
    },
    @{
        File = 'NotoSansCJKjp-Regular.otf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/OTF/Japanese/NotoSansCJKjp-Regular.otf'
        MinBytes = 5000000
    },
    @{
        File = 'NotoSansCJKjp-Bold.otf'
        Url  = 'https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/OTF/Japanese/NotoSansCJKjp-Bold.otf'
        MinBytes = 5000000
    }
)

Write-Host "Downloading ScrubbyBoo multilingual fonts to: $OutDir" -ForegroundColor Cyan

foreach ($Font in $Fonts) {
    $DestPath = Join-Path $OutDir $Font.File
    if ((Test-Path $DestPath) -and ((Get-Item $DestPath).Length -ge $Font.MinBytes)) {
        $SizeMB = [Math]::Round((Get-Item $DestPath).Length / 1MB, 2)
        Write-Host "  [SKIP] $($Font.File) already present ($SizeMB MB)" -ForegroundColor DarkGray
        continue
    }

    Write-Host "  [GET]  $($Font.File) ..." -NoNewline
    Invoke-WebRequest -Uri $Font.Url -OutFile $DestPath -UseBasicParsing -TimeoutSec 120

    $ActualBytes = (Get-Item $DestPath).Length
    if ($ActualBytes -lt $Font.MinBytes) {
        Remove-Item $DestPath -Force -ErrorAction SilentlyContinue
        throw "Downloaded file '$($Font.File)' was unexpectedly small ($ActualBytes bytes)."
    }

    $SizeMB = [Math]::Round($ActualBytes / 1MB, 2)
    Write-Host " OK ($SizeMB MB)" -ForegroundColor Green
}

Write-Host ""
Write-Host "All 6 font files ready in Tools\Fonts\." -ForegroundColor Green
Write-Host "Next: Follow Docs\VoiceCastingFontSetup.md to import into Content\ScrubbyBoo\UI\Fonts\ and create Font_ScrubbyBoo_Multilingual." -ForegroundColor Yellow
