@echo off
setlocal
pushd "%~dp0" || exit /b 1
python -m PyInstaller --noconfirm --clean --onefile --name GenPackets --add-data "%~dp0Templates;Templates" --distpath "../../../.build/packet-generator/dist" --workpath "../../../.build/packet-generator/work" --specpath "../../../.build/packet-generator" PacketGenerator.py
if errorlevel 1 goto :fail
copy /y "..\..\..\.build\packet-generator\dist\GenPackets.exe" "GenPackets.exe" >nul
if errorlevel 1 goto :fail
copy /y "GenPackets.exe" "..\..\Common\protoc-21.12-win64\bin\GenPackets.exe" >nul
if errorlevel 1 goto :fail
copy /y "Templates\PacketHandler.h" "..\..\Common\protoc-21.12-win64\bin\Templates\PacketHandler.h" >nul
if errorlevel 1 goto :fail
popd
exit /b 0
:fail
popd
exit /b 1
