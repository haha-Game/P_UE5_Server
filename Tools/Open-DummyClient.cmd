@echo off
cd /d "%~dp0.."
if not exist "UE5_Server\Server\Binaries\Release\DummyClient.exe" (
 echo Build DummyClient Release x64 in Server.sln first.
 pause
 exit /b 1
)
"UE5_Server\Server\Binaries\Release\DummyClient.exe"
