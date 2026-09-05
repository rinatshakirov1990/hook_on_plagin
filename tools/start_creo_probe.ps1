param([switch]$RunPlugin)
$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$fixturePath = Join-Path $repoPath 'x64\CreoValidation'
$launcher = Join-Path (Join-Path $repoPath 'tests\native_launchers') $(if ($RunPlugin) { 'start_graphics.cmd' } else { 'start_probe.cmd' })
$probeArguments = @($launcher)
if ($RunPlugin) { $probeArguments += 'run' }
$probePriorPath = $env:PATH
$probePriorComm = $env:PRO_COMM_MSG_EXE
$probePriorTimeout = $env:RPC_TIMEOUT
try {
    $env:PATH = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\lib;' + $env:PATH
    $env:PRO_COMM_MSG_EXE = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\obj\pro_comm_msg.exe'
    $env:RPC_TIMEOUT = '120'
    $probeProcess = Start-Process -FilePath (Join-Path $repoPath 'x64\CreoProbe\creo_probe.exe') -ArgumentList $probeArguments -WorkingDirectory $fixturePath -WindowStyle Hidden -RedirectStandardOutput (Join-Path $fixturePath 'probe.log') -RedirectStandardError (Join-Path $fixturePath 'probe.stderr.log') -PassThru
    Write-Output ('Creo probe PID: ' + $probeProcess.Id)
}
finally {
    $env:PATH = $probePriorPath
    $env:PRO_COMM_MSG_EXE = $probePriorComm
    $env:RPC_TIMEOUT = $probePriorTimeout
}
