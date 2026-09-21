param([string]$FixturePath = 'x64\AnnotationValidation')
$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$fixture = (Resolve-Path -LiteralPath (Join-Path $repoPath $FixturePath)).Path
$validationRoot = [IO.Path]::GetFullPath((Join-Path $repoPath 'x64')) + '\'
if (-not $fixture.StartsWith($validationRoot, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use an isolated fixture directory beneath this repository x64 folder.'
}
$env:PATH = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\lib;' + $env:PATH
$env:PRO_COMM_MSG_EXE = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\obj\pro_comm_msg.exe'
$env:RPC_TIMEOUT = '60'
$probe = Start-Process -FilePath (Join-Path $repoPath 'x64\AnnotationProbe\annotation_probe.exe') -ArgumentList (Join-Path $repoPath 'tests\native_launchers\start_graphics.cmd') -WorkingDirectory $fixture -WindowStyle Hidden -RedirectStandardOutput (Join-Path $fixture 'probe.log') -RedirectStandardError (Join-Path $fixture 'probe.stderr.log') -PassThru
Write-Output "Annotation probe PID: $($probe.Id)"
