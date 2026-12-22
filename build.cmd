@echo off
rem ===========================================================================
rem  Quake 4 Reborn - build script
rem
rem  Produces build\Quake4Reborn.exe: one x86 binary that runs on Windows XP SP3
rem  through Windows 11 (32- and 64-bit). Built with the current MSVC toolset
rem  but WITHOUT the C runtime (see src\rt\rt.h), SSE1 floating point
rem  (/arch:SSE: Pentium III / Athlon XP and newer, no SSE2 needed - every CPU
rem  that can run Quake 4) and a 5.01 subsystem version so XP's loader
rem  accepts it.
rem
rem  Usage:  build.cmd            release build + XP import check
rem          build.cmd nocheck    skip the import check
rem ===========================================================================
setlocal enabledelayedexpansion
set "ROOT=%~dp0"
set "OUT=%ROOT%build"
set "OBJ=%OUT%\obj"
if not exist "%OBJ%" mkdir "%OBJ%"
rem everything is compiled again; objects of renamed sources must not be linked
del /q "%OBJ%\*.obj" >nul 2>nul

rem ---- locate Visual Studio (vswhere first, then the known VS 2026 path)
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
  if defined VSINSTALL set "VCVARS=!VSINSTALL!\VC\Auxiliary\Build\vcvarsall.bat"
)
if not defined VCVARS set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" (
  echo ERROR: could not find vcvarsall.bat. Install the MSVC C++ build tools.
  exit /b 1
)
call "%VCVARS%" x86 >nul
if errorlevel 1 ( echo ERROR: vcvarsall failed & exit /b 1 )

set CFLAGS=/nologo /c /MP /O2 /Oi /GS- /GR- /EHs-c- /Zl /arch:SSE /fp:fast /W3 /wd4996 ^
 /Zc:threadSafeInit- /std:c++20 /utf-8 /DUNICODE /D_UNICODE /D_HAS_EXCEPTIONS=0 ^
 /I"%ROOT%src" /I"%ROOT%res" /Z7 /Fo"%OBJ%\\"

set SOURCES=
for %%d in (rt core game gfx ui app) do (
  for %%f in ("%ROOT%src\%%d\*.cpp") do set SOURCES=!SOURCES! "%%f"
)

echo [1/3] Compiling...
cl %CFLAGS% %SOURCES%
if errorlevel 1 ( echo BUILD FAILED: compile & exit /b 1 )

echo [2/3] Resources...
rc /nologo /fo"%OBJ%\app.res" "%ROOT%res\app.rc"
if errorlevel 1 ( echo BUILD FAILED: resources & exit /b 1 )

echo [3/3] Linking...
set OBJS=
for %%f in ("%OBJ%\*.obj") do set OBJS=!OBJS! "%%f"
link /nologo /NODEFAULTLIB /ENTRY:rt_entry /SUBSYSTEM:WINDOWS,5.01 /OSVERSION:5.1 ^
 /MACHINE:X86 /DEBUG /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /LARGEADDRESSAWARE ^
 /PDB:"%OUT%\Quake4Reborn.pdb" /OUT:"%OUT%\Quake4Reborn.exe" %OBJS% "%OBJ%\app.res" ^
 kernel32.lib user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib comdlg32.lib opengl32.lib
if errorlevel 1 ( echo BUILD FAILED: link & exit /b 1 )

rem ---- package licences next to the exe (the OFL fonts are embedded)
if not exist "%OUT%\licenses" mkdir "%OUT%\licenses"
copy /y "%ROOT%assets\fonts\OFL-*.txt" "%OUT%\licenses\" >nul

if /i "%~1"=="nocheck" goto done
rem Windows 10 and 11 have a python.exe that only opens the Store: run it to know
python -c "" >nul 2>nul
if errorlevel 1 ( echo NOTE: python not found, skipping XP import check & goto done )
python "%ROOT%tools\check_xp.py" "%OUT%\Quake4Reborn.exe"
if errorlevel 1 ( echo BUILD FAILED: XP compatibility check & exit /b 1 )

:done
echo OK: %OUT%\Quake4Reborn.exe
exit /b 0
