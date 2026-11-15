@echo off
cd /d "%~dp0.."
"UE5_Server\Server\Binaries\Release\DummyClient.exe" --interactive
pause
