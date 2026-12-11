@echo off
rem =====================================================================
rem  qt_PicRope build script
rem  Compiles Release into build-package only (no zip, no installer)
rem  Usage: build.bat          compile
rem         build.bat clean    clean then compile
rem =====================================================================
setlocal

set "ROOT=%~dp0"
set "BUILD=%ROOT%build-package"
set "QT_DIR=D:\Qt\6.11.1\mingw_64"
set "MINGW_DIR=D:\Qt\Tools\mingw1310_64"

if not exist "%QT_DIR%\bin\qmake.exe" (
    echo [ERROR] qmake not found: %QT_DIR%\bin\qmake.exe
    exit /b 1
)
if not exist "%MINGW_DIR%\bin\mingw32-make.exe" (
    echo [ERROR] mingw32-make not found: %MINGW_DIR%\bin\mingw32-make.exe
    exit /b 1
)

set "PATH=%QT_DIR%\bin;%MINGW_DIR%\bin;%PATH%"

tasklist /FI "IMAGENAME eq PicRope.exe" 2>nul | find /I "PicRope.exe" >nul
if not errorlevel 1 (
    echo [WARN] PicRope.exe is running. Please exit it first, then retry.
    pause
    exit /b 1
)

if not exist "%BUILD%" mkdir "%BUILD%"
pushd "%BUILD%"

if not exist Makefile (
    echo ==^> qmake
    qmake "%ROOT%qt_PicRope.pro" -spec win32-g++
    if errorlevel 1 goto :fail
)

if /I "%~1"=="clean" (
    echo ==^> clean
    mingw32-make -f Makefile.Release clean
)

echo ==^> build release
mingw32-make -f Makefile.Release
if errorlevel 1 goto :fail

popd
echo.
echo Done: %BUILD%\release\PicRope.exe
exit /b 0

:fail
popd
echo.
echo [FAILED] build error, see messages above.
exit /b 1
