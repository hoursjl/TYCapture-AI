param(
    [Parameter(Mandatory = $true)] [string]$Compiler,
    [string]$OutputDirectory,
    [string]$ExpectedTag
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$compilerPath = (Get-Item -LiteralPath $Compiler).FullName
$versionHeader = Get-Content -LiteralPath (Join-Path $root 'src/version.h') -Raw
if ($versionHeader -notmatch '(?m)^#define TYCAPTURE_VERSION "((?:0|[1-9]\d{0,4})\.(?:0|[1-9]\d{0,4})\.(?:0|[1-9]\d{0,4}))"\r?$') {
    throw 'Unsupported version in src/version.h.'
}
$version = $Matches[1]
if ($ExpectedTag -and $ExpectedTag -cne "v$version") { throw "Tag must be v$version." }
if (!$OutputDirectory) { $OutputDirectory = Join-Path $root "release/online-v$version" }
$output = (New-Item -Path $OutputDirectory -ItemType Directory -Force).FullName

# Publish the manifest only after every artifact is built and hashed.
$manifest = Join-Path $output 'update-windows-x64.txt'
if (Test-Path -LiteralPath $manifest) { throw "A completed release already exists at $output." }

& (Join-Path $root 'build.bat')
if ($LASTEXITCODE -ne 0) { throw "Native build failed ($LASTEXITCODE)." }
$name = "TYcapture-AI-$version.exe"
$exe = Get-Item -LiteralPath (Join-Path $root "build/$name")
if ($exe.VersionInfo.FileVersion -ne "$version.0") { throw 'Executable version mismatch.' }

& $compilerPath "/DAppVersion=$version" "/O$output" (Join-Path $PSScriptRoot 'TYcapture-AI.iss')
if ($LASTEXITCODE -ne 0) { throw "Installer build failed ($LASTEXITCODE)." }
$setup = Get-Item -LiteralPath (Join-Path $output "TYcapture-AI-Setup-$version-x64.exe")
if ($setup.Length -gt 256MB) { throw 'Installer exceeds the updater download limit.' }

$portable = @($exe.FullName) + @(
    'assets/help/TYcapture-AI-manual.docx',
    'assets/ai/THIRD-PARTY-NOTICES.txt',
    'TYcapture-AI-Help.html',
    'CHANGELOG.md'
    'TYcapture-AI-Agent接口.md'
    'TYcapture-AI-实施计划.md'
    'TYcapture-AI-二期测试说明.md'
) | ForEach-Object { if ([IO.Path]::IsPathRooted($_)) { $_ } else { Join-Path $root $_ } }
Compress-Archive -LiteralPath $portable -DestinationPath (Join-Path $output "TYcapture-AI-Portable-$version-x64.zip") -Force
$digest = (Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($manifest, "$version`n$digest`n$($setup.Length)`n", [Text.Encoding]::ASCII)
Write-Output "Release ready at $output"
