# SPDX-License-Identifier: GPL-3.0-or-later
# 11 §7 — the Windows installer and the zip: the built app with Qt, libmpv,
# OpenSSL and the Visual C++ runtime beside it.
#
#   package.ps1 -Build build -Output dist -Version 1.0.0 [-Installer]
#
# Needs windeployqt on the path, MPV_ROOT as fetch-libmpv.ps1 left it,
# OPENSSL_ROOT_DIR as fetch-openssl.ps1 left it, a Visual Studio prompt, and
# Inno Setup 6.3 for -Installer. With
# WINDOWS_CERTIFICATE (a .pfx file) and WINDOWS_CERTIFICATE_PASSWORD the app
# and the installer are signed; without them SmartScreen warns.
param(
    [Parameter(Mandatory)] [string] $Build,
    [Parameter(Mandatory)] [string] $Output,
    [Parameter(Mandatory)] [string] $Version,
    [ValidateSet("x64", "arm64")] [string] $Architecture = "x64",
    [switch] $Installer,
    [switch] $Store
)
$ErrorActionPreference = "Stop"
if ($Store -and $Installer) { throw "Store and Installer are separate packaging modes" }
if ($Store -and $env:WINDOWS_CERTIFICATE) { throw "Do not use the direct-download signing certificate for Store packages" }
$source = (Resolve-Path "$PSScriptRoot/../../..").Path
New-Item -ItemType Directory -Force $Output | Out-Null
$Output = (Resolve-Path $Output).Path
$packageArch = if ($Architecture -eq "arm64") { "arm64" } else { "x86_64" }
$name = "AlohaSocial-$Version-windows-$packageArch"
$stage = Join-Path ([IO.Path]::GetTempPath()) ([IO.Path]::GetRandomFileName()) $name
New-Item -ItemType Directory -Force $stage, "$stage/LICENSES" | Out-Null

function Invoke-Checked([string] $program, [string[]] $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with $LASTEXITCODE" }
}

function Add-Signature([string] $file) {
    if ($env:WINDOWS_CERTIFICATE) {
        Invoke-Checked signtool @("sign", "/f", $env:WINDOWS_CERTIFICATE,
            "/p", $env:WINDOWS_CERTIFICATE_PASSWORD, "/fd", "sha256",
            "/tr", "http://timestamp.digicert.com", "/td", "sha256", $file)
    }
}

Copy-Item "$Build/bin/alohasocial.exe" $stage
Copy-Item "$env:MPV_ROOT/bin/libmpv-2.dll" $stage
Copy-Item "$env:OPENSSL_ROOT_DIR/bin/libcrypto-3-$Architecture.dll" $stage
Copy-Item "$source/LICENSES/*", "$source/ACKNOWLEDGEMENTS.md" "$stage/LICENSES"
Copy-Item "$PSScriptRoot/THIRD-PARTY-SOURCES.txt" "$stage/LICENSES"
Invoke-Checked windeployqt @("--release", "--no-compiler-runtime", "--translations", "de",
    "--qmldir", "$source/app/qml", "--qmldir", "$source/app/style",
    "--plugindir", "$stage/plugins", "--qml-deploy-dir", "$stage/qml",
    "$stage/alohasocial.exe")
# Where Qt finds what windeployqt put there.
Set-Content -Encoding ascii "$stage/qt.conf" "[Paths]`nPrefix=.`nPlugins=plugins`nQmlImports=qml`nTranslations=translations"
# The app uses SQLite; the other drivers want libraries nobody has.
Get-ChildItem "$stage/plugins/sqldrivers/*.dll" | Where-Object Name -NotLike "qsqlite*" | Remove-Item

# The runtime beside the app rather than an installer inside the installer.
$runtime = Get-ChildItem "$env:VCToolsRedistDir/$Architecture" -Directory -Filter "Microsoft.VC*.CRT"
if (-not $runtime) { throw "the Visual C++ runtime was not found" }
Copy-Item "$($runtime[0].FullName)/*.dll" $stage

if ($Store) {
    try {
        & "$PSScriptRoot/package-store.ps1" -Stage $stage -Output $Output -Version $Version -Architecture $Architecture
    } finally {
        Remove-Item -LiteralPath (Split-Path -Parent $stage) -Recurse -Force
    }
    return
}

Add-Signature "$stage/alohasocial.exe"
Compress-Archive -Force $stage "$Output/$name.zip"

if ($Installer) {
    $iscc = "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
    if (-not (Test-Path $iscc)) { throw "Inno Setup 6 is not installed" }
    Invoke-Checked $iscc @("/Qp", "/DVersion=$Version", "/DArchitecture=$Architecture", "/DSource=$stage",
        "/DOutputDir=$Output", "/DOutputName=$name-setup",
        "/DIcon=$PSScriptRoot\alohasocial.ico", "$PSScriptRoot\alohasocial.iss")
    Add-Signature "$Output/$name-setup.exe"
}
Get-ChildItem $Output | Format-Table Name, Length
