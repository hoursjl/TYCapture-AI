param(
    [Parameter(Mandatory = $true)] [string]$Compiler,
    [string]$OutputDirectory,
    [string]$ExpectedTag
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$compilerPath = (Get-Item -LiteralPath $Compiler).FullName
$build = (New-Item -Path (Join-Path $root 'build') -ItemType Directory -Force).FullName
# The native build and the rolling update manifest share a workspace.
$lock = [IO.File]::Open((Join-Path $build 'package-release.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    $versionHeader = Get-Content -LiteralPath (Join-Path $root 'src/version.h') -Raw
    if ($versionHeader -notmatch '(?m)^#define TYCAPTURE_VERSION "((?:0|[1-9]\d{0,4})\.(?:0|[1-9]\d{0,4})\.(?:0|[1-9]\d{0,4}))"\r?$') {
        throw 'Unsupported version in src/version.h.'
    }
    $version = $Matches[1]
    if ($ExpectedTag -and $ExpectedTag -cne "v$version") { throw "Tag must be v$version." }
    if (!$OutputDirectory) { $OutputDirectory = Join-Path $root 'release' }
    $output = (New-Item -Path $OutputDirectory -ItemType Directory -Force).FullName

    $manifest = Join-Path $output 'update-windows-x64.txt'
    $existingVersion = $null
    if (Test-Path -LiteralPath $manifest) {
        $previous = Get-Content -LiteralPath $manifest -TotalCount 1
        if (![version]::TryParse($previous, [ref]$existingVersion)) { throw "Invalid release manifest at $manifest." }
        if ($existingVersion -ge [version]$version) { throw "Release $existingVersion already exists at $output." }
    }

    & (Join-Path $root 'build.bat')
    if ($LASTEXITCODE -ne 0) { throw "Native build failed ($LASTEXITCODE)." }
    $name = "TYcapture-AI-$version.exe"
    $exe = Get-Item -LiteralPath (Join-Path $build $name)
    if ($exe.VersionInfo.FileVersion -ne "$version.0") { throw 'Executable version mismatch.' }

    & $compilerPath "/DAppVersion=$version" "/O$output" (Join-Path $PSScriptRoot 'TYcapture-AI.iss')
    if ($LASTEXITCODE -ne 0) { throw "Installer build failed ($LASTEXITCODE)." }
    $setup = Get-Item -LiteralPath (Join-Path $output "TYcapture-AI-Setup-$version-x64.exe")
    if ($setup.Length -gt 256MB) { throw 'Installer exceeds the updater download limit.' }

    # Replace the previous manifest only after the new installer has been built and hashed.
    $digest = (Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $pending = Join-Path $output ('.update-windows-x64-' + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        [IO.File]::WriteAllText($pending, "$version`n$digest`n$($setup.Length)`n", [Text.Encoding]::ASCII)
        if ($existingVersion) { [IO.File]::Replace($pending, $manifest, [NullString]::Value) }
        else { [IO.File]::Move($pending, $manifest) }
    } finally {
        [IO.File]::Delete($pending)
    }
    Write-Output "Release ready at $output"
} finally {
    $lock.Dispose()
}
