<#
.SYNOPSIS
Builds and tests the release, then writes the installer, the zip file, the SBOM and their
checksums to build\packages. It publishes nothing.

.EXAMPLE
.\tools\package.ps1
#>
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (git status --porcelain) { throw 'Commit all changes first, so that the packages match a commit.' }
$commit = git rev-parse HEAD
if ((Get-Content CMakeLists.txt -Raw) -notmatch 'project\(\w+ VERSION (\d+\.\d+\.\d+)') { throw 'No version found.' }
$version = $Matches[1]
$name = "ProCon2SteamBridge-$version"

powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1 -Step release
if ($LASTEXITCODE -ne 0) { throw 'The release build or its tests failed.' }

# The compiler for the installer. This only unpacks it; nothing is installed.
$innoVersion = '7.1.1'
$innoHash = '116cc1548c861f2f9bb9aef9b3017ed834e49804b6435853a8b6ba2e8f76ba67'
$archive = Join-Path $root "build\downloads\innosetup-$innoVersion.zip"
$inno = Join-Path $root "build\innosetup-$innoVersion"
New-Item -ItemType Directory -Force (Split-Path $archive) | Out-Null
if (-not (Test-Path $archive)) {
    $ProgressPreference = 'SilentlyContinue' # The progress bar makes downloads very slow.
    Invoke-WebRequest -UseBasicParsing -OutFile $archive `
        "https://api.nuget.org/v3-flatcontainer/tools.innosetup/$innoVersion/tools.innosetup.$innoVersion.nupkg"
}
if ((Get-FileHash $archive).Hash -ne $innoHash) { throw "$archive has the wrong hash." }
Expand-Archive $archive $inno -Force

# Everything below is made again each time.
$output = Join-Path $root 'build\packages'
if (Test-Path $output) { Remove-Item -Recurse -Force $output }
$files = Join-Path $output $name
New-Item -ItemType Directory $files | Out-Null
Copy-Item build\release\bin\ProCon2SteamBridge.exe, THIRD_PARTY_NOTICES.txt $files
Copy-Item LICENSE "$files\LICENSE.txt"
Copy-Item packaging\README.txt $files

# A program must not show who built it, or where.
$program = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes("$files\ProCon2SteamBridge.exe"))
foreach ($private in $root, $env:USERPROFILE) {
    foreach ($text in $private, $private.Replace('\', '/'), (($private.ToCharArray() -join "`0"))) {
        if ($program.IndexOf($text, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "The program contains the path $private." }
    }
}

Compress-Archive $files "$output\$name-portable.zip"
& "$inno\tools\ISCC.exe" /Qp "/DVersion=$version" "/DSource=$files" "/DOutput=$output" packaging\installer.iss
if ($LASTEXITCODE -ne 0) { throw 'Building the installer failed.' }

# The parts of the program that are not ours. Keep it in step with THIRD_PARTY_NOTICES.txt.
$opus = Get-Content cmake\Opus.cmake -Raw
if ($opus -notmatch 'opus-(\d[\d.]*)\.tar\.gz\s+URL_HASH SHA256=(\w+)') { throw 'No Opus version found.' }
$sbom = [ordered]@{
    bomFormat = 'CycloneDX'; specVersion = '1.6'; version = 1
    metadata = [ordered]@{
        component = [ordered]@{
            type = 'application'; name = 'ProCon2 Steam Bridge'; version = $version
            licenses = @(@{ license = @{ id = 'MIT' } })
            hashes = @([ordered]@{ alg = 'SHA-256'; content = (Get-FileHash "$files\ProCon2SteamBridge.exe").Hash.ToLower() })
            properties = @([ordered]@{ name = 'commit'; value = $commit })
        }
    }
    components = @(
        [ordered]@{
            type = 'library'; name = 'opus'; version = $Matches[1]
            licenses = @(@{ license = @{ id = 'BSD-3-Clause' } })
            externalReferences = @([ordered]@{
                    type = 'distribution'; url = "https://downloads.xiph.org/releases/opus/opus-$($Matches[1]).tar.gz"
                    hashes = @([ordered]@{ alg = 'SHA-256'; content = $Matches[2] })
                })
        },
        [ordered]@{
            type = 'library'; name = 'SDL'; description = 'Adapted code only; see THIRD_PARTY_NOTICES.txt'
            licenses = @(@{ license = @{ id = 'Zlib' } })
        },
        [ordered]@{
            type = 'library'; name = 'Pad2Link'; description = 'Adapted code only; see THIRD_PARTY_NOTICES.txt'
            licenses = @(@{ license = @{ id = 'MIT' } })
        }
    )
}
[IO.File]::WriteAllText("$output\$name-sbom.cdx.json", ($sbom | ConvertTo-Json -Depth 10))

$sums = Get-ChildItem $output -File | ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName).Hash.ToLower(), $_.Name }
[IO.File]::WriteAllLines("$output\SHA256SUMS.txt", [string[]]$sums)
Write-Host "Version $version from commit ${commit}:"
$sums | Write-Host
