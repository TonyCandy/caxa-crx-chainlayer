@echo off
rem ============================================================
rem  build.bat -- build CxChainLayer.crx (x64)
rem  usage: build.bat [Release|Debug]   default: Release
rem  looks for MSBuild in D:\BuildTools, then VS2022, then PATH
rem  NOTE: keep this file ASCII-only (cmd.exe reads it as ANSI)
rem ============================================================
setlocal
set CFG=%~1
if "%CFG%"=="" set CFG=Release

set MSBUILD=
for %%P in (
  "D:\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
  "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
  "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
  "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
) do (
  if exist %%P set MSBUILD=%%~P
)
if not defined MSBUILD (
  for /f "delims=" %%I in ('where MSBuild.exe 2^>nul') do if not defined MSBUILD set MSBUILD=%%I
)
if not defined MSBUILD (
  echo [build] MSBuild.exe not found. Install VS Build Tools first.
  exit /b 1
)

echo [build] MSBuild : %MSBUILD%
echo [build] Config  : %CFG% x64

"%MSBUILD%" "%~dp0CxChainLayer.sln" /p:Configuration=%CFG% /p:Platform=x64 /v:m /nologo /m
if errorlevel 1 (
  echo.
  echo [build] FAILED - see compiler/linker errors above.
  exit /b 1
)

echo.
echo [build] OK: %~dp0bin\x64\%CFG%\CxChainLayer.crx
exit /b 0
