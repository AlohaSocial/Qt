# SPDX-License-Identifier: GPL-3.0-or-later
# 01 §4 — libmpv for Windows: one pinned build, checked against its hash, with
# an import library MSVC can link (the archive only carries a MinGW one).
#
#   fetch-libmpv.ps1 -Destination C:\libmpv [-Download C:\cache]
#
# Needs 7z, and dumpbin and lib from a Visual Studio prompt. Point MPV_ROOT at
# the destination afterwards. The build is under the GPL, see
# ACKNOWLEDGEMENTS.md.
param(
    [Parameter(Mandatory)] [string] $Destination,
    [ValidateSet("x64", "arm64")] [string] $Architecture = "x64",
    [string] $Download = (Join-Path ([IO.Path]::GetTempPath()) "aloha-libmpv")
)
$ErrorActionPreference = "Stop"
# SourceForge keeps every build; the GitHub mirror drops them after a month.
if ($Architecture -eq "arm64") {
    $name = "mpv-dev-aarch64-20261108-git-55d3feb45c.7z"
    $sha256 = "f7d3b2d97d07b5758cb277412ed95dc55aac2112397b6d06161d0b58c3e941fc"
} else {
    $name = "mpv-dev-x86_64-20261108-git-55d3feb45c.7z"
    $sha256 = "7c147cb7ceaba717414e782ef4398de728f679db6e86daaa8aeb175670cb7994"
}
$url = "https://downloads.sourceforge.net/project/mpv-player-windows/libmpv/$name"

New-Item -ItemType Directory -Force $Download, $Destination, "$Destination/lib", "$Destination/bin" | Out-Null
$archive = Join-Path $Download $name

function Test-Archive {
    (Test-Path $archive) -and ((Get-FileHash $archive -Algorithm SHA256).Hash -eq $sha256)
}

for ($try = 1; -not (Test-Archive); $try++) {
    if ($try -gt 4) { throw "$name could not be downloaded, or is not the file it should be" }
    Remove-Item -Force -ErrorAction SilentlyContinue $archive
    curl.exe --location --fail --silent --show-error --retry 3 --retry-all-errors --output $archive $url
}

& 7z x "-o$Destination" -y $archive | Out-Null
if ($LASTEXITCODE -ne 0) { throw "7z failed" }
Move-Item -Force "$Destination/libmpv-2.dll" "$Destination/bin/"
# CMake would find the MinGW import library by its name.
Remove-Item -Force -ErrorAction SilentlyContinue "$Destination/libmpv.dll.a"

# "    12    B 000A1B20 mpv_command" — keep the names of the client API.
$names = & dumpbin /nologo /exports "$Destination/bin/libmpv-2.dll" |
    ForEach-Object { if ($_ -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(mpv_\w+)') { $Matches[1] } }
if ($names.Count -lt 40) { throw "dumpbin found only $($names.Count) mpv functions" }
@("LIBRARY libmpv-2.dll", "EXPORTS") + $names | Set-Content -Encoding ascii "$Destination/lib/mpv.def"
& lib /nologo "/machine:$Architecture" "/def:$Destination/lib/mpv.def" "/out:$Destination/lib/mpv.lib"
if ($LASTEXITCODE -ne 0) { throw "lib failed" }
Write-Host "libmpv is in $Destination ($($names.Count) functions)"
