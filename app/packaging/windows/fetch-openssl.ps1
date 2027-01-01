# SPDX-License-Identifier: GPL-3.0-or-later
# 01 §1 — OpenSSL for Windows: one pinned build, checked against its hash. The
# app uses only the native libcrypto-3 DLL of it.
#
#   fetch-openssl.ps1 -Destination C:\openssl [-Download C:\cache]
#
# Needs 7z. Point OPENSSL_ROOT_DIR at the architecture folder in the destination
# afterwards.
param(
    [Parameter(Mandatory)] [string] $Destination,
    [ValidateSet("x64", "arm64")] [string] $Architecture = "x64",
    [string] $Download = (Join-Path ([IO.Path]::GetTempPath()) "aloha-openssl")
)
$ErrorActionPreference = "Stop"
# The project publishes no builds of its own; this one is FireDaemon's, from the
# unchanged source, with its hash on https://kb.firedaemon.com/a/4000121705.
# 3.5 gets security fixes until April 2030.
$name = "openssl-3.5.10.zip"
$url = "https://download.firedaemon.com/FireDaemon-OpenSSL/$name"
$sha256 = "4526dede16e734b270873920ff5c49b3902bdc00c63dd8fb140e76d225553c98"

New-Item -ItemType Directory -Force $Download, $Destination | Out-Null
$archive = Join-Path $Download $name

function Test-Archive {
    (Test-Path $archive) -and ((Get-FileHash $archive -Algorithm SHA256).Hash -eq $sha256)
}

for ($try = 1; -not (Test-Archive); $try++) {
    if ($try -gt 4) { throw "$name could not be downloaded, or is not the file it should be" }
    Remove-Item -Force -ErrorAction SilentlyContinue $archive
    curl.exe --location --fail --silent --show-error --retry 3 --retry-all-errors --output $archive $url
}

# The archive has the builds for the other processors too.
& 7z x "-o$Destination" -y $archive $Architecture "LICENSE.txt" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "7z failed" }
foreach ($file in "bin/libcrypto-3-$Architecture.dll", "lib/libcrypto.lib", "include/openssl/evp.h") {
    if (-not (Test-Path "$Destination/$Architecture/$file")) { throw "$name has no $file" }
}
Write-Host "OpenSSL is in $Destination/$Architecture"
