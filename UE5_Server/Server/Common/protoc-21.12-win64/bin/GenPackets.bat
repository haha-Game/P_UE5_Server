@echo off
if /i "%~1"=="--locked" goto generate
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0GeneratePackets.ps1"
exit /b %errorlevel%
:generate
setlocal
pushd "%~dp0" || exit /b 1
for %%I in ("%~dp0..\..\..\..\..\S1\S1\S1") do set "UE_PROJECT=%%~fI"
if not exist "%UE_PROJECT%\S1.uproject" goto :fail
for %%P in (Enum Struct Protocol) do (
  protoc.exe -I=. --cpp_out=. %%P.proto
  if errorlevel 1 goto :fail
)
GenPackets.exe --path=./Protocol.proto --output=ClientPacketHandler --recv=S_ --send=C_
if errorlevel 1 goto :fail
GenPackets.exe --path=./Protocol.proto --output=ServerPacketHandler --recv=C_ --send=S_
if errorlevel 1 goto :fail
for %%D in (GameServer DummyClient) do (
  for %%P in (Enum Struct Protocol) do (
    call :copy_if_changed "%%P.pb.h" "..\..\..\%%D\%%P.pb.h"
    if errorlevel 1 goto :fail
    call :copy_if_changed "%%P.pb.cc" "..\..\..\%%D\%%P.pb.cc"
    if errorlevel 1 goto :fail
  )
)
call :copy_if_changed ServerPacketHandler.h "..\..\..\GameServer\ServerPacketHandler.h"
if errorlevel 1 goto :fail
call :copy_if_changed ClientPacketHandler.h "..\..\..\DummyClient\ClientPacketHandler.h"
if errorlevel 1 goto :fail
for %%P in (Enum Struct Protocol) do (
  call :copy_if_changed "%%P.pb.h" "%UE_PROJECT%\Source\S1\Network\%%P.pb.h"
  if errorlevel 1 goto :fail
  call :copy_if_changed "%%P.pb.cc" "%UE_PROJECT%\Source\S1\Network\%%P.pb.cc"
  if errorlevel 1 goto :fail
)
call :copy_if_changed ClientPacketHandler.h "%UE_PROJECT%\Source\S1\ClientPacketHandler.h"
if errorlevel 1 goto :fail
rem Remove only the intermediate files produced above, after all copies succeed.
for %%P in (Enum Struct Protocol) do del /q "%%P.pb.h" "%%P.pb.cc"
del /q ClientPacketHandler.h ServerPacketHandler.h
popd
exit /b 0
:fail
echo Packet generation failed.
popd
exit /b 1

:copy_if_changed
if exist "%~2" (
  fc /b "%~1" "%~2" >nul 2>&1
  if not errorlevel 1 exit /b 0
)
copy /y "%~1" "%~2" >nul
exit /b %errorlevel%
