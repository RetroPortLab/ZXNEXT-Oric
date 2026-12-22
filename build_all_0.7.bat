@echo off
setlocal enabledelayedexpansion
rem NEXTOric (KS3): builds the core in a fresh Vivado, then copies the
rem bitstream to any Next SD card it finds (TBBLUE.FW or \machines), into
rem \machines\oric (made if missing, with its core.cfg and core.nxi), and
rem makes \oric for the ROMs, tapes, disks and snapshots.
rem The BASIC ROMs aren't in the release (0.4): users supply their own.
rem A card here gets them from sdcard\oric if they are there and the card has none.
rem This file is named for the version (build_all_0.7.bat now) and is renamed
rem with every one.
rem It also makes a release named after ..\VERSION (0.7: the one place it is
rem written; corever checks the .bit's version first, NextCores\tools_misc\corever):
rem release\ZXNEXT-Oric v0.7\ (the files as they go on the SD card) and
rem release\ZXNEXT-Oric v0.7.zip.
rem Vivado's output goes to vivado\build\vivado.log too.
rem If the build fails, vivado\build\utilization_synth_hier.rpt says how
rem big each part came out (it is written before placing).
rem Made by Claude for Tyke's Retro Port Lab builds.
cd /d "%~dp0vivado"

rem ---- find Vivado (PATH first, then the usual install folders)
set VIV=
where vivado.bat >nul 2>&1 && set VIV=vivado
if not defined VIV for /d %%D in (D:\AMDDesignTools\* C:\AMDDesignTools\* E:\AMDDesignTools\* C:\Xilinx\Vivado\* D:\Xilinx\Vivado\* C:\Xilinx\* D:\Xilinx\*) do (
	if exist "%%D\Vivado\bin\vivado.bat" set "VIV=%%D\Vivado\bin\vivado.bat"
	if exist "%%D\bin\vivado.bat" set "VIV=%%D\bin\vivado.bat"
)
if not defined VIV (
	echo Vivado not found. Run this from a Vivado command prompt, or add its bin folder to PATH.
	pause & exit /b 1
)
echo Vivado: !VIV!

rem ---- the release name: ..\VERSION (0.7 -> ZXNEXT-Oric v0.7: every release
rem zip is ZXNEXT-<Machine> v<version>.zip)
set VER=
if exist "..\VERSION" set /p VER=<"..\VERSION"
if not defined VER ( echo No VERSION file in the core's folder. & pause & exit /b 1 )
set "REL=ZXNEXT-Oric v!VER!"
set "CVDIR=%~dp0..\..\tools_misc\corever"
echo Release: !REL!
set FAILED=

echo.
echo ===== Oric =====
if not exist "build\" mkdir "build"
if exist "build\nextoric.bit" del "build\nextoric.bit"
call "!VIV!" -mode batch -nojournal -log build\vivado.log -source build.tcl
if not exist "build\nextoric.bit" ( echo *** ORIC FAILED *** & set "FAILED=!FAILED! Oric" )

rem ---- (0.7) corever must read the version back from the .bit; if not, the
rem file goes nowhere.  (A clone of the repository alone has no corever: skipped.)
if exist "build\nextoric.bit" if exist "!CVDIR!\check_version.bat" (
	set SHOWN=
	if exist "build\version.txt" set /p SHOWN=<"build\version.txt"
	call "!CVDIR!\check_version.bat" "build\nextoric.bit" "!SHOWN!"
	if errorlevel 1 (
		echo *** VERSION CHECK FAILED: nothing copied ***
		set "FAILED=!FAILED! version"
		move /y "build\nextoric.bit" "build\nextoric_badversion.bit" >nul
	)
)

if exist "build\nextoric.bit" (
	echo.
	echo ===== release\!REL! =====
	if exist "..\release\!REL!\" rmdir /s /q "..\release\!REL!"
	if not exist "..\release\!REL!\machines\oric\" mkdir "..\release\!REL!\machines\oric"
	if not exist "..\release\!REL!\oric\" mkdir "..\release\!REL!\oric"
	copy /y "build\nextoric.bit" "..\release\!REL!\machines\oric\core3.bit" >nul
	copy /y "..\sdcard\machines\oric\core.cfg" "..\release\!REL!\machines\oric\" >nul
	copy /y "..\sdcard\machines\oric\core.nxi" "..\release\!REL!\machines\oric\" >nul
	copy /y "..\README.md" "..\release\!REL!\" >nul
	if exist "..\release\!REL!.zip" del "..\release\!REL!.zip"
	powershell -NoProfile -Command "Compress-Archive -Path '..\release\!REL!\*' -DestinationPath '..\release\!REL!.zip' -Force" && echo   release\!REL!.zip
	rem (the next build's VERSION must not be lower than this)
	>"..\release\last_version.txt" echo !VER!
)

echo.
echo ===== copying to SD cards =====
set FOUND=
rem (a Next card: TBBLUE.FW at its root, or a \machines folder)
for %%L in (D E F G H I J K L M N O P Q R S T U V W X Y Z) do (
 set CARD=
 if exist "%%L:\TBBLUE.FW" set CARD=1
 if exist "%%L:\machines\" set CARD=1
 if "!CARD!"=="1" (
	set FOUND=1
	echo SD card on %%L:
	if exist "build\nextoric.bit" (
		if not exist "%%L:\machines\oric\" mkdir "%%L:\machines\oric"
		copy /y "build\nextoric.bit" "%%L:\machines\oric\core3.bit" >nul && echo   machines\oric\core3.bit
		copy /y "..\sdcard\machines\oric\core.cfg" "%%L:\machines\oric\" >nul
		if not exist "%%L:\machines\oric\core.nxi" copy /y "..\sdcard\machines\oric\core.nxi" "%%L:\machines\oric\" >nul
		if not exist "%%L:\oric\" mkdir "%%L:\oric"
		for %%R in (atmos.rom oric1.rom pravetz8d.rom) do if not exist "%%L:\oric\%%R" if exist "..\sdcard\oric\%%R" copy /y "..\sdcard\oric\%%R" "%%L:\oric\" >nul
	)
) )
if not defined FOUND echo No Next SD card found: copy vivado\build\nextoric.bit to \machines\oric\core3.bit by hand.
echo.
if defined FAILED ( echo FAILED:!FAILED!  -- tell Claude, and send vivado\build\ reports if asked ) else echo Build OK: !REL!
pause
