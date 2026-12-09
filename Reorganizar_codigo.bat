@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
echo Reorganizando el codigo del proyecto en carpetas...
echo (cierra antes Unreal Editor y Visual Studio)
echo.
set "PY=C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
if exist "%PY%" (
  "%PY%" "Saved\carlafix\reorg.py"
) else (
  where py >nul 2>nul && (py -3 "Saved\carlafix\reorg.py") || (python "Saved\carlafix\reorg.py")
)
echo.
if exist "Saved\reorg.log" type "Saved\reorg.log"
echo.
pause
