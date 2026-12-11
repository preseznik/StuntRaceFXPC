[CmdletBinding()]
param(
    [switch]$FrameworkDependent,
    [switch]$BundleToolchain,
    [string]$OutputDirectory,
    [string]$UpscalerRuntimeDirectory
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $root 'artifacts/launcher' }
$output = [IO.Path]::GetFullPath($OutputDirectory)
if (-not $output.StartsWith($root + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Launcher packaging output must be inside this workspace.' }
if ((Test-Path -LiteralPath $output) -and
    (Get-ChildItem -LiteralPath $output -Force | Select-Object -First 1)) {
    throw 'The launcher output is not empty. Select a fresh -OutputDirectory to avoid including existing files.'
}
if ($UpscalerRuntimeDirectory) {
    $runtime = (Get-Item -LiteralPath $UpscalerRuntimeDirectory).FullName
    $fsrFiles = @('srf_fsr11.dll', 'amd_fidelityfx_loader_dx12.dll', 'amd_fidelityfx_upscaler_dx12.dll')
    $crtFiles = @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')
    $crt = @($crtFiles | Where-Object { Test-Path -LiteralPath (Join-Path $runtime $_) -PathType Leaf })
    if ($fsrFiles | Where-Object { !(Test-Path -LiteralPath (Join-Path $runtime $_) -PathType Leaf) }) {
        throw 'Upscaler runtime directory must contain the full FSR DLL set.'
    }
    if ($crt.Count -gt 0 -and $crt.Count -ne $crtFiles.Count) {
        throw 'An app-local Visual C++ runtime must include all three runtime DLLs.'
    }
}
$env:DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE = 'true'
$env:MSBuildEnableWorkloadResolver = 'false'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_CLI_HOME = Join-Path $root 'build/dotnet-home'
$env:NUGET_PACKAGES = Join-Path $root '.tools/nuget-packages'
$selfContained = if ($FrameworkDependent) { 'false' } else { 'true' }
& dotnet publish (Join-Path $root 'launcher/StuntRaceFX.Launcher.csproj') -c Release -r win-x64 --self-contained $selfContained -o $output -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:DebugType=None
if ($LASTEXITCODE -ne 0) { throw 'Launcher publish failed.' }
$source = Join-Path $output 'source'
New-Item -ItemType Directory -Path $source -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'CMakeLists.txt') -Destination $source
foreach ($directory in @('src', 'include')) {
    $inputDirectory = Join-Path $root $directory
    foreach ($file in Get-ChildItem -LiteralPath $inputDirectory -Recurse -File) {
        if ($file.Extension -notin @('.cpp', '.hpp', '.h', '.inc')) { continue }
        $relative = [IO.Path]::GetRelativePath($root, $file.FullName)
        $target = Join-Path $source $relative
        New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    }
}
# CMake embeds Adventure Trax's terrain relief when it builds the game.
Copy-Item -LiteralPath (Join-Path $root 'src/adventure_relief.bin') -Destination (Join-Path $source 'src/adventure_relief.bin')
# Ship only the driving inputs BuildPipeline uses for previews and build validation.
$replays = New-Item -ItemType Directory -Path (Join-Path $source 'replays') -Force
$replayNames = foreach ($course in @('easy_ride', 'aqua_tunnel', 'sunset_valley', 'night_owl', 'kings_forest', 'sea_breeze',
                                     'white_land', 'night_cruise', 'lake_side', 'big_ravine', 'sky_ramp', 'harbor_city')) {
    foreach ($driver in @('clean', 'coupe', 'f_type')) { "${course}_${driver}_inputs.csv" }
}
foreach ($name in ($replayNames + 'ember_mesa_kestrel_inputs.csv' + 'kasumi_loop_cargo_inputs.csv' + 'lunar_outpost_4wd_inputs.csv')) {
    Copy-Item -LiteralPath (Join-Path $root "tests/fixtures/$name") -Destination $replays.FullName
}

if ($BundleToolchain) {
    $manifestPath = Join-Path $root '.tools/toolchain.json'
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    if ($manifest.developmentOnly) { throw 'Cannot package a development-only toolchain. Bootstrap the pinned portable tools first.' }
    $destination = Join-Path $source '.tools'
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    Copy-Item -LiteralPath $manifestPath -Destination $destination
    Copy-Item -LiteralPath (Join-Path $root '.tools/dependencies.json') -Destination $destination
    foreach ($directory in @('llvm-mingw-20250826-ucrt-x86_64', 'cmake-3.31.8-windows-x86_64', 'ninja-1.13.1', 'sdl3-3.4.16', 'openxr-1.1.53')) {
        Copy-Item -LiteralPath (Join-Path $root ".tools/$directory") -Destination $destination -Recurse -Force
    }
} else {
    New-Item -ItemType Directory -Path (Join-Path $source '.tools') -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $root '.tools/dependencies.json') -Destination (Join-Path $source '.tools') -Force
    # SDL is required by the native source even for external-tool development packages.
    New-Item -ItemType Directory -Path (Join-Path $source '.tools') -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $root '.tools/sdl3-3.4.16') -Destination (Join-Path $source '.tools') -Recurse -Force
    Copy-Item -LiteralPath (Join-Path $root '.tools/openxr-1.1.53') -Destination (Join-Path $source '.tools') -Recurse -Force
    # Checkout development package uses the local toolchain manifest without copying binaries.
    # It is explicitly labelled development-only, even when the host tools are portable.
    $manifestPath = Join-Path $root '.tools/toolchain.json'
    if (Test-Path -LiteralPath $manifestPath) {
        $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
        $newDigests = @{}
        foreach ($key in @('compiler', 'cmake', 'ninja')) {
            $old = $manifest.$key
            $resolved = [IO.Path]::GetFullPath($old, (Join-Path $root '.tools'))
            $newDigests[$resolved] = $manifest.fileDigests.$old
            $manifest.$key = $resolved
        }
        $manifest.developmentOnly = $true
        $manifest.name += ' (external tools; development package)'
        $manifest.fileDigests = $newDigests
        New-Item -ItemType Directory -Path (Join-Path $source '.tools') -Force | Out-Null
        $manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $source '.tools/toolchain.json') -Encoding utf8
    }
}
if ($UpscalerRuntimeDirectory) {
    $destination = New-Item -ItemType Directory -Path (Join-Path $source '.tools/upscalers') -Force
    foreach ($name in ($fsrFiles + $crt)) {
        Copy-Item -LiteralPath (Join-Path $runtime $name) -Destination $destination.FullName
    }
    $agility = Join-Path $runtime 'D3D12/D3D12Core.dll'
    if (Test-Path -LiteralPath $agility -PathType Leaf) {
        $agilityDestination = New-Item -ItemType Directory -Path (Join-Path $destination.FullName 'D3D12') -Force
        Copy-Item -LiteralPath $agility -Destination $agilityDestination.FullName
    }
    foreach ($name in @('AMD-FSR-SDK-LICENSE.md', 'Microsoft-DirectX-Agility-SDK-LICENSE.txt')) {
        $notice = Join-Path $runtime $name
        if (Test-Path -LiteralPath $notice -PathType Leaf) {
            $licenses = New-Item -ItemType Directory -Path (Join-Path $output 'licenses') -Force
            Copy-Item -LiteralPath $notice -Destination $licenses.FullName
        }
    }
}
Copy-Item -LiteralPath (Join-Path $root 'launcher/package/README.md') -Destination $output
$buildNumber = (Get-Item -LiteralPath (Join-Path $output 'StuntRaceFX.Launcher.exe')).VersionInfo.FileBuildPart
Copy-Item -LiteralPath (Join-Path $root "launcher/package/StuntRaceFXPC-Build-$buildNumber-Release-Notes.txt") -Destination $output
Copy-Item -LiteralPath (Join-Path $root 'launcher/package/THIRD_PARTY_NOTICES.md') -Destination $output
Write-Host "Launcher package: $output"
Write-Host 'The package contains the native course sources and tools for local ROM extraction.'
