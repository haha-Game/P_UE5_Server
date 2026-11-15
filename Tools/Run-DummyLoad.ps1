param([ValidateRange(1,50)][int]$Count=10,[ValidateRange(10,3600)][int]$Seconds=90)
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Logs=Join-Path $Root '.scratch/dummy-load'
New-Item -ItemType Directory -Force $Logs | Out-Null
$Stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
$Stem=Join-Path $Logs "load-$Count-$Stamp"
$Exe=Join-Path $Root 'UE5_Server/Server/Binaries/Release/DummyClient.exe'
$Proc=Start-Process -FilePath $Exe -ArgumentList @('--count',"$Count",'--seconds',"$Seconds",'--report',"$Stem.json") -WorkingDirectory $Root -WindowStyle Hidden -PassThru -RedirectStandardOutput "$Stem.log" -RedirectStandardError "$Stem-error.log"
$null=$Proc.Handle
$Tracked=@(Get-Process -Name GameServer,AIServer,UnrealEditor -ErrorAction SilentlyContinue)+@($Proc)
$Previous=@{};foreach($P in $Tracked){$P.Refresh();$Previous[$P.Id]=$P.CPU}
$Samples=[System.Collections.Generic.List[object]]::new()
$Timer=[Diagnostics.Stopwatch]::StartNew();$Last=0.0
while(-not $Proc.HasExited){
 Start-Sleep -Seconds 1
 $Now=$Timer.Elapsed.TotalSeconds;$Delta=$Now-$Last;$Last=$Now
 foreach($P in $Tracked){
  try{$P.Refresh();if($P.HasExited){continue};$Cpu=$P.CPU;$Samples.Add([pscustomobject]@{Seconds=[math]::Round($Now,2);Name=$P.ProcessName;Pid=$P.Id;CPUCorePercent=[math]::Round(100*($Cpu-$Previous[$P.Id])/$Delta,2);MemoryMB=[math]::Round($P.WorkingSet64/1MB,2)});$Previous[$P.Id]=$Cpu}catch{}
 }
 $Proc.Refresh()
}
$Proc.WaitForExit();$Samples | Export-Csv -NoTypeInformation -Encoding UTF8 "$Stem-cpu.csv"
Write-Output "Result=$Stem.json Exit=$($Proc.ExitCode)"
Get-Content "$Stem.json"

$Summary=Get-Content "$Stem.json" -Raw | ConvertFrom-Json
if($Summary.entered -ne $Count -or $Summary.invalid_packets -ne 0 -or $Summary.snapshot_hash_mismatches -ne 0 -or $Summary.casts_released -eq 0){exit 1}
