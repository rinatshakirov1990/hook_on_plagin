param(
    [string]$MSBuildPath = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\MSBuild\Current\Bin\MSBuild.exe',
    [string]$CreoCommonFiles = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files'
)

$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not (Test-Path -LiteralPath $MSBuildPath)) { throw "MSBuild not found: $MSBuildPath" }
if (-not (Test-Path -LiteralPath (Join-Path $CreoCommonFiles 'protoolkit\includes\ProToolkit.h'))) {
    throw "Creo 8 Toolkit SDK not found: $CreoCommonFiles"
}

Push-Location -LiteralPath $repoPath
try {
    & $MSBuildPath 'panel_drawings.sln' /p:Configuration=Release /p:Platform=x64 "/p:CreoCommonFiles=$CreoCommonFiles" /m /nologo /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { throw 'Plugin build failed' }
    & $MSBuildPath 'tests\panel_drawings_tests.vcxproj' /p:Configuration=Release /p:Platform=x64 "/p:CreoCommonFiles=$CreoCommonFiles" /m /nologo /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { throw 'Contract test build failed' }
    & '.\x64\Tests\panel_drawings_tests.exe'
    if ($LASTEXITCODE -ne 0) { throw 'Contract tests failed' }
    Write-Host "DLL ready: $repoPath\x64\Release\panel_drawings.dll"
}
finally { Pop-Location }
