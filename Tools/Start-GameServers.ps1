param([ValidateSet('Debug','Release')][string]$Configuration = 'Debug')
$ErrorActionPreference = 'Stop'
$ProjectRoot = Split-Path $PSScriptRoot -Parent
$LogRoot = Join-Path $ProjectRoot '.scratch/ai-server'
New-Item -ItemType Directory -Path $LogRoot -Force | Out-Null
$Executables = @(
    (Join-Path $ProjectRoot "AIServer/Binaries/$Configuration/AIServer.exe"),
    (Join-Path $ProjectRoot "UE5_Server/Server/Binaries/$Configuration/GameServer.exe")
)
foreach ($Executable in $Executables) {
    if (-not (Test-Path -LiteralPath $Executable)) { throw "Build this executable first: $Executable" }
}
foreach ($Executable in $Executables) {
    $Name = [IO.Path]::GetFileNameWithoutExtension($Executable)
    $Existing = Get-CimInstance Win32_Process -Filter "name='$Name.exe'" | Where-Object { $_.ExecutablePath -eq $Executable }
    if ($Existing) { Write-Host "$Name is already running."; continue }
    $Stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    Start-Process -FilePath $Executable -WorkingDirectory $ProjectRoot -WindowStyle Hidden -RedirectStandardOutput (Join-Path $LogRoot "$Name-$Stamp.log") -RedirectStandardError (Join-Path $LogRoot "$Name-$Stamp-error.log")
    Write-Host "Started $Name. Logs: $LogRoot"
}
