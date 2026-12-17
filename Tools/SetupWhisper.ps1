<#
.SYNOPSIS
    Clones whisper.cpp, builds ScrubbyWhisperBridge.dll + whisper/ggml DLLs
    (with automatic Vulkan GPU detection when Vulkan SDK is installed),
    stages them to Binaries/Win64/VoiceCasting/, and downloads the quantized
    multilingual Whisper model to Content/ScrubbyBoo/VoiceCasting/Models/.
#>
param(
    [string]$Model = "small-q5_1",
    [string]$WhisperTag = "v1.7.6",
    [switch]$ForceCPU,
    [switch]$SkipBuild,
    [switch]$SkipModel,
    [switch]$Force
)

$ErrorActionPreference = "Stop"

$RepoRoot = Split-Path -Parent $PSScriptRoot
$BridgeDir = Join-Path $PSScriptRoot "WhisperBridge"
$WhisperSrcDir = Join-Path $BridgeDir "whisper.cpp"
$BuildDir = Join-Path $BridgeDir "build"
$DllOutDir = Join-Path $RepoRoot "Binaries\Win64\VoiceCasting"
$ModelDir = Join-Path $RepoRoot "Content\ScrubbyBoo\VoiceCasting\Models"

function Find-CMake {
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -property installationPath
        if ($vsPath) {
            $vsCmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
            if (Test-Path $vsCmake) { return $vsCmake }
        }
    }
    throw "cmake.exe not found. Install CMake or Visual Studio 2022 C++ CMake tools."
}

function Find-VulkanSDK {
    if ($env:VULKAN_SDK -and (Test-Path (Join-Path $env:VULKAN_SDK "Include\vulkan\vulkan.h"))) {
        return $env:VULKAN_SDK
    }
    if (Test-Path "C:\VulkanSDK") {
        $latest = Get-ChildItem "C:\VulkanSDK" -Directory | Sort-Object Name -Descending | Select-Object -First 1
        if ($latest -and (Test-Path (Join-Path $latest.FullName "Include\vulkan\vulkan.h"))) {
            return $latest.FullName
        }
    }
    return $null
}

if (-not $SkipBuild) {
    $cmake = Find-CMake
    Write-Host "[VoiceCasting] Using CMake: $cmake" -ForegroundColor Cyan

    if (-not (Test-Path (Join-Path $WhisperSrcDir "CMakeLists.txt"))) {
        Write-Host "[VoiceCasting] Cloning whisper.cpp ($WhisperTag)..." -ForegroundColor Cyan
        if (Test-Path $WhisperSrcDir) {
            Remove-Item -Recurse -Force $WhisperSrcDir
        }
        & git clone --depth 1 --branch $WhisperTag https://github.com/ggml-org/whisper.cpp.git $WhisperSrcDir
        if ($LASTEXITCODE -ne 0) {
            Write-Warning "Tag $WhisperTag clone failed; falling back to default branch..."
            & git clone --depth 1 https://github.com/ggml-org/whisper.cpp.git $WhisperSrcDir
            if ($LASTEXITCODE -ne 0) { throw "Failed to clone whisper.cpp." }
        }
    }
    elseif ($Force) {
        Write-Host "[VoiceCasting] Updating existing whisper.cpp checkout..." -ForegroundColor Cyan
        & git -C $WhisperSrcDir fetch --depth 1 origin $WhisperTag
        & git -C $WhisperSrcDir checkout FETCH_HEAD
    }

    if ($Force -and (Test-Path $BuildDir)) {
        Remove-Item -Recurse -Force $BuildDir
    }

    $vulkanSdk = if ($ForceCPU) { $null } else { Find-VulkanSDK }
    $vulkanExtraArgs = @()
    $vulkanFlag = "OFF"
    if ($vulkanSdk) {
        $env:VULKAN_SDK = $vulkanSdk
        $vulkanFlag = "ON"
        Write-Host "[VoiceCasting] Vulkan SDK detected ($vulkanSdk) -> enabling GPU acceleration." -ForegroundColor Green
    }
    elseif (-not $ForceCPU) {
        $ue5VulkanInclude = "C:\Program Files\Epic Games\UE_5.6\Engine\Source\ThirdParty\Vulkan\Include"
        $cachedVulkanLib = Join-Path $BuildDir "vulkan-1.lib"
        $glslcCmd = Get-Command glslc.exe -ErrorAction SilentlyContinue
        $glslcPath = if ($glslcCmd) { $glslcCmd.Source } else { "C:\Program Files\Unity\Hub\Editor\6000.2.9f1\Editor\Data\PlaybackEngines\AndroidPlayer\NDK\shader-tools\windows-x86_64\glslc.exe" }

        if ((Test-Path (Join-Path $ue5VulkanInclude "vulkan\vulkan.h")) -and (Test-Path $cachedVulkanLib) -and (Test-Path $glslcPath)) {
            $vulkanFlag = "ON"
            $vulkanExtraArgs += "-DVulkan_INCLUDE_DIR=$ue5VulkanInclude"
            $vulkanExtraArgs += "-DVulkan_LIBRARY=$cachedVulkanLib"
            $vulkanExtraArgs += "-DVulkan_GLSLC_EXECUTABLE=$glslcPath"
            Write-Host "[VoiceCasting] Fallback Vulkan toolchain detected (UE5 Include + glslc) -> enabling GPU acceleration." -ForegroundColor Green
        }
        else {
            Write-Host "[VoiceCasting] Vulkan SDK not detected -> building CPU AVX2 backend." -ForegroundColor Yellow
        }
    }
    else {
        Write-Host "[VoiceCasting] -ForceCPU specified -> building CPU AVX2 backend." -ForegroundColor Yellow
    }

    Write-Host "[VoiceCasting] Configuring ScrubbyWhisperBridge (SCRUBBY_ENABLE_VULKAN=$vulkanFlag)..." -ForegroundColor Cyan
    & $cmake -S $BridgeDir -B $BuildDir -G "Visual Studio 17 2022" -A x64 "-DSCRUBBY_ENABLE_VULKAN=$vulkanFlag" @vulkanExtraArgs
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

    Write-Host "[VoiceCasting] Building ScrubbyWhisperBridge (Release x64)..." -ForegroundColor Cyan
    & $cmake --build $BuildDir --config Release --target ScrubbyWhisperBridge --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed." }

    New-Item -ItemType Directory -Force -Path $DllOutDir | Out-Null
    $dlls = Get-ChildItem -Path $BuildDir -Recurse -Filter "*.dll" | Where-Object { $_.FullName -match "\\Release\\" -or $_.Directory.Name -eq "Release" }
    if ($dlls.Count -eq 0) {
        $dlls = Get-ChildItem -Path $BuildDir -Recurse -Filter "*.dll"
    }
    if ($dlls.Count -eq 0) {
        throw "No built DLLs found under $BuildDir."
    }

    foreach ($dll in $dlls) {
        Copy-Item -Force $dll.FullName -Destination (Join-Path $DllOutDir $dll.Name)
        Write-Host "[VoiceCasting] Staged DLL: $($dll.Name)" -ForegroundColor Green
    }
}

if (-not $SkipModel) {
    New-Item -ItemType Directory -Force -Path $ModelDir | Out-Null
    $ModelFileName = "ggml-$Model.bin"
    $ModelDest = Join-Path $ModelDir $ModelFileName
    $ModelUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/$ModelFileName"

    $NeedsDownload = $Force -or (-not (Test-Path $ModelDest)) -or ((Get-Item $ModelDest).Length -lt 1048576)
    if ($NeedsDownload) {
        Write-Host "[VoiceCasting] Downloading $ModelFileName from Hugging Face..." -ForegroundColor Cyan
        $TempDest = "$ModelDest.downloading"
        if (Test-Path $TempDest) { Remove-Item -Force $TempDest }

        $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
        if ($curl) {
            & $curl.Source -L --fail --progress-bar -o $TempDest $ModelUrl
            if ($LASTEXITCODE -ne 0) {
                if (Test-Path $TempDest) { Remove-Item -Force $TempDest }
                throw "Failed to download $ModelUrl"
            }
        }
        else {
            Invoke-WebRequest -Uri $ModelUrl -OutFile $TempDest -UseBasicParsing
        }

        Move-Item -Force $TempDest $ModelDest
        $SizeMb = [math]::Round((Get-Item $ModelDest).Length / 1MB, 1)
        Write-Host "[VoiceCasting] Saved model: $ModelDest ($SizeMb MB)" -ForegroundColor Green
    }
    else {
        $SizeMb = [math]::Round((Get-Item $ModelDest).Length / 1MB, 1)
        Write-Host "[VoiceCasting] Model already present: $ModelDest ($SizeMb MB)" -ForegroundColor Green
    }
}

Write-Host "[VoiceCasting] Setup complete." -ForegroundColor Green
