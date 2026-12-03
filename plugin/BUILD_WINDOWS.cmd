@echo off
setlocal
cd /d "%~dp0"
title Rubber Duck Compressor R025 Build
if not exist "%~dp0BUILD.py" (
  echo BUILD NOT STARTED: BUILD.py is missing alongside this launcher.
  echo Extract the entire ZIP using Extract All, then run BUILD_WINDOWS.cmd in the extracted folder.
  echo BUILD NOT STARTED: missing BUILD.py in "%~dp0">"%TEMP%\RUBBER_DUCK_R025_LAUNCH_ERROR.txt"
  echo Log: "%TEMP%\RUBBER_DUCK_R025_LAUNCH_ERROR.txt"
  pause
  exit /b 2
)
py -3 -u BUILD.py %*
set "RC=%ERRORLEVEL%"
echo.
if not "%RC%"=="0" (
  echo BUILD FAILED - exit code %RC%
  if exist BUILD_LOG.txt (
    echo Send "%~dp0BUILD_LOG.txt".
  ) else (
    echo BUILD NOT STARTED or log could not be created. Check Python and folder permissions.
    echo BUILD FAILED before log creation - exit code %RC% in "%~dp0">"%TEMP%\RUBBER_DUCK_R025_LAUNCH_ERROR.txt"
    echo Log: "%TEMP%\RUBBER_DUCK_R025_LAUNCH_ERROR.txt"
  )
) else (
  echo BUILD FINISHED - see result above.
)
echo Press any key to close this window.
pause >nul
exit /b %RC%
