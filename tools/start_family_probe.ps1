param(
    [string]$FixturePath = 'x64\FamilyValidation2827',
    [ValidateSet('HOOKON_1800X550_A','HOOKON_1050X1200_A')]
    [string]$InstanceName = 'HOOKON_1800X550_A'
)
$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$fixture = (Resolve-Path -LiteralPath (Join-Path $repoPath $FixturePath)).Path
$validationRoot = [IO.Path]::GetFullPath((Join-Path $repoPath 'x64')) + '\'
if (-not $fixture.StartsWith($validationRoot, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use an isolated fixture directory beneath this repository x64 folder.'
}
$priorPath = $env:PATH
$priorComm = $env:PRO_COMM_MSG_EXE
$priorTimeout = $env:RPC_TIMEOUT
try {
    $env:PATH = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\lib;' + $env:PATH
    $env:PRO_COMM_MSG_EXE = 'C:\Program Files\PTC\Creo 8.0.12.0\Common Files\x86e_win64\obj\pro_comm_msg.exe'
    $env:RPC_TIMEOUT = '60'
    $arguments = @((Join-Path $repoPath 'tests\native_launchers\start_graphics.cmd'), $InstanceName)
    $probe = Start-Process -FilePath (Join-Path $repoPath 'x64\FamilyProbe\family_probe.exe') -ArgumentList $arguments -WorkingDirectory $fixture -WindowStyle Hidden -RedirectStandardOutput (Join-Path $fixture 'family.log') -RedirectStandardError (Join-Path $fixture 'probe.stderr.log') -PassThru
    Write-Output "Family probe PID: $($probe.Id)"
}
finally {
    $env:PATH = $priorPath
    $env:PRO_COMM_MSG_EXE = $priorComm
    $env:RPC_TIMEOUT = $priorTimeout
}
