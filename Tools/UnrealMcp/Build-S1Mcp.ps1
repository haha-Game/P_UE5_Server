$ErrorActionPreference = 'Stop'
$workspaceRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$clientRoot = 'C:\Moon\AgentEngine\MoonAgent\tools\UnrealMcp'
$projectFile = Join-Path $workspaceRoot 'S1\S1\S1\S1.uproject'
New-Item -ItemType Directory -Force (Join-Path $PSScriptRoot 'Logs') | Out-Null
$engineRoot = 'C:\Program Files\Epic Games\UE_5.8'

$runningEditor = Get-CimInstance Win32_Process -Filter "Name = 'UnrealEditor.exe'" |
    Where-Object { $_.CommandLine -like "*$projectFile*" }
if ($runningEditor) {
    throw 'Close the S1 editor before rebuilding its plugin. Unsaved work is not closed automatically.'
}
dotnet build (Join-Path $clientRoot 'UnrealAgentClient.csproj') -c Release -o (Join-Path $clientRoot 'bin\Release') --nologo
if ($LASTEXITCODE -ne 0) { throw 'C# client build failed.' }
& (Join-Path $engineRoot 'Engine\Build\BatchFiles\Build.bat') S1Editor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE "-Log=$PSScriptRoot\Logs\S1-MCP-build.log"
if ($LASTEXITCODE -ne 0) { throw 'S1 editor/plugin build failed.' }
