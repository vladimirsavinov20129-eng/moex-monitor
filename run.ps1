[CmdletBinding()]
param(
    [switch]$BuildOnly,
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$projectRoot = $PSScriptRoot
$buildDirectory = Join-Path $projectRoot "build\release"

function Find-VisualStudio {
    $vswhereCandidates = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe",
        "$env:ProgramFiles\Microsoft Visual Studio\Installer\vswhere.exe"
    )
    $vswhere = $vswhereCandidates |
        Where-Object { Test-Path $_ } |
        Select-Object -First 1

    if (-not $vswhere) {
        throw "Visual Studio Installer (vswhere.exe) was not found. Install Visual Studio with 'Desktop development with C++'."
    }

    $installationPath = & $vswhere `
        -latest `
        -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath

    if (-not $installationPath) {
        throw "MSVC tools were not found. Add the 'Desktop development with C++' workload in Visual Studio Installer."
    }

    return $installationPath.Trim()
}

function Import-DeveloperEnvironment([string]$visualStudioPath) {
    $developerCommand = Join-Path $visualStudioPath "Common7\Tools\VsDevCmd.bat"
    if (-not (Test-Path $developerCommand)) {
        throw "VsDevCmd.bat was not found at $developerCommand"
    }

    $environmentLines = & $env:ComSpec /s /c "`"$developerCommand`" -no_logo -arch=amd64 && set"
    if ($LASTEXITCODE -ne 0) {
        throw "Could not initialize the Visual Studio developer environment."
    }

    foreach ($line in $environmentLines) {
        if ($line -match "^([^=]+)=(.*)$") {
            Set-Item -Path "Env:$($matches[1])" -Value $matches[2]
        }
    }
}

function Find-Tool(
    [string]$name,
    [string[]]$candidates
) {
    $command = Get-Command $name -ErrorAction SilentlyContinue
    if ($command) {
        return $command.Source
    }

    $candidate = $candidates |
        Where-Object { $_ -and (Test-Path $_) } |
        Select-Object -First 1
    if (-not $candidate) {
        throw "$name was not found in Visual Studio or PATH."
    }
    return $candidate
}

function Initialize-LocalVcpkg(
    [string]$git,
    [string]$root,
    [string]$baseline
) {
    $executable = Join-Path $root "vcpkg.exe"
    if (Test-Path $executable) {
        return $executable
    }

    Write-Host "      Preparing a local vcpkg copy (first run only)..."
    if (-not (Test-Path (Join-Path $root ".git"))) {
        $parent = Split-Path $root -Parent
        New-Item -ItemType Directory -Force $parent | Out-Null
        & $git clone --filter=blob:none --no-checkout `
            https://github.com/microsoft/vcpkg.git $root | Out-Host
        if ($LASTEXITCODE -ne 0) {
            throw "Could not clone vcpkg."
        }
    }

    & $git -C $root checkout --detach $baseline | Out-Host
    if ($LASTEXITCODE -ne 0) {
        throw "Could not checkout vcpkg baseline $baseline."
    }

    & (Join-Path $root "bootstrap-vcpkg.bat") -disableMetrics | Out-Host
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $executable)) {
        throw "Could not bootstrap local vcpkg."
    }
    return $executable
}

try {
    Set-Location $projectRoot

    Write-Host "[1/4] Detecting Visual Studio..."
    $visualStudioPath = Find-VisualStudio
    $env:VSLANG = "1033"
    Import-DeveloperEnvironment $visualStudioPath

    $cmake = Find-Tool "cmake.exe" @(
        (Join-Path $visualStudioPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe")
    )
    $ninja = Find-Tool "ninja.exe" @(
        (Join-Path $visualStudioPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe")
    )
    $git = (Get-Command git.exe -ErrorAction Stop).Source
    $manifest = Get-Content (Join-Path $projectRoot "vcpkg.json") -Raw |
        ConvertFrom-Json
    $baseline = $manifest.'builtin-baseline'
    if (-not $baseline) {
        throw "vcpkg.json does not specify builtin-baseline."
    }
    $vcpkg = Initialize-LocalVcpkg `
        $git `
        (Join-Path $projectRoot "build\tools\vcpkg") `
        $baseline
    $vcpkgRoot = Split-Path $vcpkg -Parent
    $toolchain = Join-Path $vcpkgRoot "scripts\buildsystems\vcpkg.cmake"
    if (-not (Test-Path $toolchain)) {
        throw "vcpkg toolchain was not found at $toolchain"
    }

    $vcpkgCache = Join-Path $projectRoot "build\vcpkg-cache"
    $env:VCPKG_DOWNLOADS = Join-Path $vcpkgCache "downloads"
    $env:VCPKG_DEFAULT_BINARY_CACHE = Join-Path $vcpkgCache "binaries"
    $env:X_VCPKG_REGISTRIES_CACHE = Join-Path $vcpkgCache "registries"
    New-Item -ItemType Directory -Force `
        $env:VCPKG_DOWNLOADS, `
        $env:VCPKG_DEFAULT_BINARY_CACHE, `
        $env:X_VCPKG_REGISTRIES_CACHE | Out-Null

    if ($Clean -and (Test-Path $buildDirectory)) {
        Write-Host "[2/4] Removing the previous build..."
        Remove-Item -LiteralPath $buildDirectory -Recurse -Force
    } else {
        Write-Host "[2/4] Preparing the build..."
    }

    & $cmake `
        -S $projectRoot `
        -B $buildDirectory `
        -G Ninja `
        "-DCMAKE_MAKE_PROGRAM=$ninja" `
        "-DCMAKE_BUILD_TYPE=Release" `
        "-DCMAKE_TOOLCHAIN_FILE=$toolchain" `
        "-DVCPKG_TARGET_TRIPLET=x64-windows"
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configuration failed."
    }

    Write-Host "[3/4] Building MOEX Monitor..."
    & $cmake --build $buildDirectory --config Release
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed."
    }

    $executable = Join-Path $buildDirectory "moex-monitor.exe"
    if (-not (Test-Path $executable)) {
        throw "The executable was not created at $executable"
    }

    if ($BuildOnly) {
        Write-Host "[4/4] Build complete: $executable"
        exit 0
    }

    Write-Host "[4/4] Starting MOEX Monitor..."
    Write-Host "Press Ctrl+C to stop.`n"
    & $executable (Join-Path $projectRoot "config.json")
    exit $LASTEXITCODE
} catch {
    Write-Error $_
    exit 1
} finally {
    Set-Location $projectRoot
}
