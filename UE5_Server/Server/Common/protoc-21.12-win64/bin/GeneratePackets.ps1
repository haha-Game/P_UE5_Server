$ErrorActionPreference = 'Stop'
# Serialize generation across projects; unchanged outputs keep their timestamps.
$mutex = [System.Threading.Mutex]::new($false, 'Local\MoonUE5PacketGeneration')
$acquired = $false
$generationExitCode = 1
try {
    try { $acquired = $mutex.WaitOne(120000) }
    catch [System.Threading.AbandonedMutexException] { $acquired = $true }
    if (-not $acquired) { throw 'Timed out waiting for packet generation.' }
    & (Join-Path $PSScriptRoot 'GenPackets.bat') '--locked'
    $generationExitCode = $LASTEXITCODE
} finally {
    if ($acquired) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
exit $generationExitCode
