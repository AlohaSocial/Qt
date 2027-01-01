# SPDX-License-Identifier: GPL-3.0-or-later
# Package the already deployed native Qt application, without a direct-download
# installer or signing certificate. Microsoft signs accepted Store submissions.
param(
    [Parameter(Mandatory)] [string] $Stage,
    [Parameter(Mandatory)] [string] $Output,
    [Parameter(Mandatory)] [string] $Version,
    [ValidateSet("x64", "arm64")] [string] $Architecture
)
$ErrorActionPreference = "Stop"
if ($Version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
    throw "Expected CMake major.minor.patch version, got $Version"
}
$parts = @($Version.Split('.') | ForEach-Object { [int]$_ })
if ($parts[0] -eq 0 -or ($parts | Where-Object { $_ -gt 65535 })) {
    throw "Version is outside the Microsoft Store version range"
}
$packageVersion = "$Version.0"
$Stage = (Resolve-Path $Stage).Path
$Output = (Resolve-Path $Output).Path
if (-not (Test-Path -LiteralPath "$Stage/alohasocial.exe")) { throw "Missing application" }

# The packaged executable and our required native dependencies must agree.
$machine = if ($Architecture -eq "arm64") { 0xAA64 } else { 0x8664 }
foreach ($file in @("alohasocial.exe", "libmpv-2.dll", "libcrypto-3-$Architecture.dll", "Qt6Core.dll")) {
    $bytes = [IO.File]::ReadAllBytes((Join-Path $Stage $file))
    $offset = [BitConverter]::ToInt32($bytes, 0x3c)
    if ([BitConverter]::ToUInt32($bytes, $offset) -ne 0x4550 -or
        [BitConverter]::ToUInt16($bytes, $offset + 4) -ne $machine) {
        throw "Unexpected PE architecture: $file"
    }
}

# The images derive from the project's original artwork.
Add-Type -AssemblyName System.Drawing
$assets = Join-Path $Stage "Assets"
New-Item -ItemType Directory -Force $assets | Out-Null
$logo = [Drawing.Image]::FromFile((Resolve-Path "$PSScriptRoot/../icons/hicolor/512x512/com.nextcloud.AlohaSocial.png").Path)
try {
    foreach ($asset in @(@{Name="StoreLogo"; Size=50},
                         @{Name="Square44x44Logo"; Size=44},
                         @{Name="Square150x150Logo"; Size=150})) {
        $bitmap = [Drawing.Bitmap]::new($asset.Size, $asset.Size)
        try {
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            try {
                $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $graphics.DrawImage($logo, 0, 0, $asset.Size, $asset.Size)
            } finally { $graphics.Dispose() }
            $bitmap.Save((Join-Path $assets "$($asset.Name).png"), [Drawing.Imaging.ImageFormat]::Png)
        } finally { $bitmap.Dispose() }
    }
} finally { $logo.Dispose() }
$manifest = (Get-Content -Raw "$PSScriptRoot/AppxManifest.xml.in").Replace("@VERSION@", $packageVersion).Replace("@ARCH@", $Architecture)
Set-Content -LiteralPath "$Stage/AppxManifest.xml" -Value $manifest -Encoding utf8

# Visual Studio's developer prompt usually supplies MakeAppx. The installed
# Windows SDK's x64 tool is also supported on Windows 11 ARM64 via emulation.
$makeappx = Get-Command makeappx.exe -ErrorAction SilentlyContinue
if ($makeappx) {
    $tool = $makeappx.Source
} else {
    $tool = Get-ChildItem "${env:ProgramFiles(x86)}/Windows Kits/10/bin/*/x64/makeappx.exe" |
        Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $tool) { throw "The Windows SDK MakeAppx tool is required" }
$package = Join-Path $Output "AlohaSocial-$packageVersion-$Architecture.msix"
# Do not bypass MakeAppx schema and semantic validation.
& $tool pack /v /o /d $Stage /p $package
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $package)) { throw "MakeAppx pack failed" }
