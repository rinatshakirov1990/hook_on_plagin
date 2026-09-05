param(
    [string]$CreoRoot,
    [switch]$UseLocalBuild
)

$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$dllRelativePath = if ($UseLocalBuild) { 'x64\Release\panel_drawings.dll' } else { 'bin\creo8\panel_drawings.dll' }
$dllPath = Join-Path $repoPath $dllRelativePath
if (-not (Test-Path -LiteralPath $dllPath -PathType Leaf)) { throw "Plugin DLL not found: $dllPath" }

if (-not $UseLocalBuild) {
    $manifest = Get-Content -LiteralPath (Join-Path $repoPath 'bin\creo8\build-info.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if ((Get-FileHash -LiteralPath $dllPath -Algorithm SHA256).Hash -ne $manifest.dll_sha256) {
        throw 'Bundled DLL checksum does not match bin/creo8/build-info.json'
    }
}

# Locate Creo 8 only. Never select another installed major version automatically.
if (-not $CreoRoot) {
    $ptcPath = Join-Path $env:ProgramFiles 'PTC'
    if (Test-Path -LiteralPath $ptcPath) {
        $installed = @(Get-ChildItem -LiteralPath $ptcPath -Directory | Where-Object {
            $_.Name -match '^Creo 8\.\d+\.\d+\.\d+$' -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'Parametric\bin\parametric.exe')) -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'Parametric\bin\parametric.psf'))
        } | Sort-Object { [version]($_.Name.Substring(5)) } -Descending)
        $matchingBuild = $installed | Where-Object Name -eq 'Creo 8.0.12.0' | Select-Object -First 1
        if ($matchingBuild) { $CreoRoot = $matchingBuild.FullName }
        elseif ($installed.Count -gt 0) { $CreoRoot = $installed[0].FullName }
    }
}

$creoExe = $null
$creoPsf = $null
if ($CreoRoot) {
    $CreoRoot = (Resolve-Path -LiteralPath $CreoRoot).Path
    $creoExe = Join-Path $CreoRoot 'Parametric\bin\parametric.exe'
    $creoPsf = Join-Path $CreoRoot 'Parametric\bin\parametric.psf'
    if (-not (Test-Path -LiteralPath $creoExe -PathType Leaf) -or
        -not (Test-Path -LiteralPath $creoPsf -PathType Leaf)) {
        throw "Creo installation is incomplete: $CreoRoot"
    }
}

function Write-LocalBytes([string]$Path, [byte[]]$Content) {
    if (Test-Path -LiteralPath $Path) {
        if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($Path)) -eq [Convert]::ToBase64String($Content)) { return }
        $backupPath = $Path + '.local-backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
        Copy-Item -LiteralPath $Path -Destination $backupPath
        Write-Output "Saved previous settings: $backupPath"
    }
    [IO.File]::WriteAllBytes($Path, $Content)
}

function Write-LocalConfiguration([string]$Path, [string]$Content) {
    Write-LocalBytes $Path ([Text.Encoding]::UTF8.GetBytes($Content))
}

$registryPath = Join-Path $repoPath 'protk.dat'
$registryLines = @(
    'NAME       panel_drawings'
    'STARTUP    dll'
    ('EXEC_FILE  ' + $dllPath)
    ('TEXT_DIR   ' + $repoPath)
    'FAIL_TOL   TRUE'
    'ALLOW_STOP TRUE'
    'REVISION   1'
    'END'
)
Write-LocalConfiguration $registryPath (($registryLines -join "`r`n") + "`r`n")

$configPath = Join-Path $repoPath 'config.pro'
$registryLine = 'toolkit_registry_file ' + $registryPath
[byte[]]$configBytes = @()
if (Test-Path -LiteralPath $configPath) { $configBytes = [IO.File]::ReadAllBytes($configPath) }
$config = [Text.Encoding]::UTF8.GetString($configBytes).TrimStart([char]0xFEFF)
# Preserve other local configuration lines. Do not edit Creo's installation or user profile.
if (-not (($config -split '\r?\n') -contains $registryLine)) {
    $prefix = if ($configBytes.Length -gt 0 -and $configBytes[-1] -ne 10) { "`r`n" } else { '' }
    [byte[]]$updatedConfig = $configBytes + [Text.Encoding]::UTF8.GetBytes($prefix + $registryLine + "`r`n")
    Write-LocalBytes $configPath $updatedConfig
}

if ($creoExe) {
    # Percent signs must be doubled in batch-file literals; delayed expansion stays off.
    $batchExe = $creoExe.Replace('%', '%%')
    $batchPsf = $creoPsf.Replace('%', '%%')
    $launcher = @(
        '@echo off'
        'setlocal DisableDelayedExpansion'
        'cd /d "%~dp0"'
        ('start "" "' + $batchExe + '" "' + $batchPsf + '"')
    )
    Write-LocalConfiguration (Join-Path $repoPath 'start_creo_local.bat') (($launcher -join "`r`n") + "`r`n")
    Write-Output "Creo launcher prepared for: $CreoRoot"
} else {
    Write-Output 'Creo 8 was not found in Program Files/PTC. Register protk.dat manually in Creo 8.'
    Write-Output 'To prepare the launcher, rerun with -CreoRoot pointing to the Creo 8 installation.'
}

Write-Output "Registration ready: $registryPath"
Write-Output "Plugin DLL: $dllPath"
Write-Output 'Target build: Creo 8.0.12.0, Windows x64. See docs/WORK_COMPUTER_RU.md.'
